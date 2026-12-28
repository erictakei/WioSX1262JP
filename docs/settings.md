# Check a proposed radio profile

Use [CheckSettings](../examples/CheckSettings/CheckSettings.ino) on Arduino or run `./tools/check` from the checkout. Both use [the same C++ function](../src/Settings.cpp). Checking has no radio side effects. It describes a single transmitter sending identical, independent direct LoRa frames on a fixed channel. It excludes acknowledgements, repeats, hopping, mixed traffic and [LoRaWAN](lorawan.md).

```sh
./tools/check payloadBytes=20
./tools/check payloadBytes=20 sf=10 periodMs=500
./tools/check payloadBytes=20 powerDbm=14 frequencyKHz=923300
```

The first command returns `verification_required`. The second exceeds the projected hourly budget. The third reports both power and frequency errors. Fix every finding and run the check again. No output constitutes permission to transmit.

## Single-frame checks for other libraries

Call `WioSX1262JP::checkFrame(settings)` with the effective radio values and total bytes supplied to the LoRa PHY. The [adapter example](lorawan.md) counts the LoRaWAN header, any options and the MIC. Restrict this model to explicit headers with payload CRC and the supported modulation settings. Do not infer settings from a region label or substitute sample defaults for missing network data.

`checkFrame` uses the same channel, sensing, power, modulation, burst and pause calculations as `check`. It ignores `periodMs`. It returns `hourlyUs = 0` for unavailable history and always includes `Issue::schedule` at level `verify` alongside the four hardware checks. Neither function controls a transmitter. Use `planUplink(settings, phyBytes)` for the corresponding hardware reservation on a finished network packet. Its length argument replaces `payloadBytes` without narrowing first.

## Checking a W1 packet before sending

```sh
./tools/check applicationBytes=9 periodMs=30000
./tools/check applicationBytes=12 frequencyKHz=923300 bandwidthKHz=250 senseWidthKHz=400 senseUs=1000
./tools/check applicationBytes=250
```

The `applicationBytes` mode runs `checkPacket(settings, applicationBytes)`. It adds the 5-byte W1 header, uses `planUplink`, then checks periodic limits against the reservation when a positive interval is supplied. The first example reserves 53,344 µs and requires 50,000 µs of silence. The hourly calculation sets the minimum integer period to 534 ms. The second selects a two-unit transmission with short sensing. The third fails on burst duration with the default PHY even though 255 bytes fit in the FIFO.

For an event or mixed traffic, run `./tools/check applicationBytes=20 periodMs=0`. The W1 plan reserves 68,704 µs for this packet with the default PHY. Here `hourlyUs=0` means no periodic forecast is available. The radio checks each packet against its live history. [Power loss can leave this history incomplete](radio.md#time-and-storage) in default mode.

The radio rounds predicted airtime plus 5,000 µs up to a whole number of 15.625 µs chip ticks. It rounds that timeout up to whole microseconds and reserves another 2,000 µs. These margins are engineering choices. `timeoutTicks` and `reservedUs` are zero for ideal checks or unavailable plans. A hardware proposal also reports `schedule` because only [the radio](radio.md) checks live usage. No setting clears the separate verification findings.

## Inputs

Supply each name at most once with a signed 32-bit decimal integer. Omitted inputs take the defaults below. The checker reports the effective inputs in `settings`. Choose one length argument. Supplying both length keys is a syntax error. The fixed raw receiver keeps its defaults.

| Field | Default | Interpretation |
| --- | ---: | --- |
| `applicationBytes` | omitted | 1–250 bytes passed to `Radio::send`. Use this mode for W1 hardware. |
| `payloadBytes` | 0 | Ideal full PHY payload, 1–255 bytes including framing. Exclude preamble, PHY header and PHY CRC. In `Radio::begin` leave zero to support variable lengths or specify the exact size including the 5-byte header. |
| `frequencyKHz` | 923200 | Center frequency in kHz. For BW125 use 920600–928000 in steps of 200. For BW250 use 920700–927900 in steps of 200, excluding the CH32/33 pairing at 922300. |
| `bandwidthKHz` | 125 | 125 or 250. Timing rules can further restrict the grid. |
| `powerDbm` | 8 | Requested module output. Above 10 is an error. Below −9 exceeds the estimator's supported radio range. |
| `sf` | 7 | Spreading factor from 7 to 12 for estimation. |
| `codingRate` | 5 | Denominator from 5 to 8 for rates 4/5 through 4/8. |
| `preamble` | 8 | Preamble symbols, 8–65535 for estimation. |
| `senseUs` | 6000 | Requested sensing duration excluding settling. Seeed specifies a minimum of 128 µs. At 5,000 µs the ARIB channel and pause rules change. The driver supports up to 20,000 µs. |
| `senseWidthKHz` | 200 | Modelled effective coverage of one or two units, 200 or 400 respectively. A receiver filter setting cannot prove this. |
| `busyDbm` | −80 | Fixed by Seeed. Omit this field or supply exactly −80. Other values produce a `threshold` error. Verify sensitivity at the antenna input. |
| `tenfoldPause` | 0 | Enter 1 to extend each post-TX pause to at least ten times the charged duration. In Arduino use `true` or `false`. The existing minimum and rolling checks always apply. |
| `persistAirtime` | 0 | Enter 1 to save an upper bound in NVS or 0 to use RAM and RTC only. In Arduino use `true` or `false`. Only radio initialization clears a disabled history. The checker never touches flash. |
| `nvsWriteIntervalSec` | 300 | Minimum seconds since the last write before lowering a stored peak. An increase can occur immediately. Zero also disables persistence. Negative values produce `storageInterval`. |
| `periodMs` | 30000 | Positive start-to-start interval in milliseconds. Zero selects on-demand W1 packets with `applicationBytes`. The ideal `payloadBytes` checker requires a positive interval. Enforced within the current boot. Schedule the application period separately across deep sleep. |

See [how the library applies Seeed and ARIB constraints](japan-giteki.md#how-the-library-applies-the-evidence). The project applies the stricter supplier burst and hourly envelope even to long sensing. Short sensing uses at least 2,001 µs silence in this integer model. The one-unit rule above 200 ms can require longer. The RAM simulator uses `check` and waits one configured interval between copies.

For hardware, `planUplink` and `checkPacket` use `reservedUs` to select the applicable pause. The driver also checks live usage before allowing any attempt. A period that fits the ideal `check` can fail `checkPacket` with `pause`. See [sleep and reset behavior](radio.md#time-and-storage).

## Interpret the report

| Exit | Status | Action |
| ---: | --- | --- |
| 0 | `verification_required` | No numeric or support failure detected. Verify antenna, host, sensing and RF measurements separately. |
| 2 | `error` | Correct the inputs or the modelled operating conditions. Errors take precedence over unsupported choices. |
| 3 | `unsupported` | The driver or estimator cannot support this candidate. No fallback is applied. |
| 64 | Input syntax failure | Inspect stderr for the argument number. Unknown keys, repeated keys, overflow and fractional values are rejected before checking. |

On a completed check, stdout contains one JSON object. `offline` is always true for this tool. Read **all** entries in `issues`. Each has `level`, `code` and `message`. Use the code for automation. Compiler and tool failures also stop the command. Require a valid report before using any number.

- `airtimeUs` includes an explicit header, CRC, preamble and automatic low-data-rate optimization. It excludes ramp and hardware delays.
- `requiredPauseUs` is the minimum before the optional pause. `minPauseUs` includes any extension. The ideal checker uses `airtimeUs` and the W1 checker uses `reservedUs`. For example, `./tools/check applicationBytes=20 periodMs=0 tenfoldPause=1` reports 50,000 µs required and 687,040 µs effective. Only the 68,704 µs reservation consumes hourly headroom.
- `hourlyUs` is the maximum occupied time in a sliding hour for the periodic waveform or the corresponding reservation in W1 mode. With all units in microseconds it is `floor(H/P) × A + min(H mod P, A)` for hour H, period P and burst A. The estimate assumes non-overlapping packets and no retries.
- A zero for an unavailable estimate cannot establish a safe value. Hardware verification issues remain even on a clean numerical result.

In C++ use `Report::has(Level::error)`, `Report::has(Level::unsupported)` and `Report::has(Issue::power)` to branch. Iterate through issues below `Issue::count` for all diagnostics. Do not persist the internal bit positions as an external protocol.
