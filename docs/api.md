# WioSX1262JP 0.4.0 · Arduino API reference

Include `<WioSX1262JP.h>`. Public declarations live in [WioSX1262JP.h](../src/WioSX1262JP.h) and [Settings.h](../src/Settings.h) under `WioSX1262JP`. Hardware support is limited to the **XIAO ESP32S3 + Wio-SX1262 B2B kit**, Arduino-ESP32 3.3.11 and RadioLib 7.7.1 with SPI checks enabled. `version` is `0x000400`.

**Only `Radio::send` can request transmission.** A report cannot authorize RF. A `verify` finding stays visible and does not block the driver. Review the [hardware evidence](japan-giteki.md) before use.

## Simple Arduino sketches

The same [`<WioSX1262JP.h>`](../src/WioSX1262JP.h) header provides the `LoRaJP` object and `WioSX1262JP::Radio`. They share a single radio. Initialize it once in `setup()`. The [sender](../examples/SimpleSender/SimpleSender.ino) and [receiver](../examples/SimpleReceiver/SimpleReceiver.ino) share Network ID 1234 and use Device IDs 1 and 2. They use the default PHY and the same W1 checks as `Radio`.

| Call | Behavior |
| --- | --- |
| `LoRaJP.setNetworkId(1234)` | Choose the project number. All its boards share this value. |
| `LoRaJP.setDeviceId(1)` | Choose a unique number for this board within its project. |
| `LoRaJP.setAirtimePersistence(enabled)` | Default `false` uses RAM + RTC and clears saved airtime at initialization. To recover across power loss set `true` before every initialization. The station ID stays in NVS. |
| `LoRaJP.setNvsWriteIntervalSec(seconds)` | Advanced setting. Minimum time since a write before lowering an old peak, default 300 seconds. An increase always takes priority. Zero disables persistence even with the switch on. Negative values fail validation. |
| `LoRaJP.setChannel(38)` | [Choose a channel](#manual-channel-selection) before or after initialization. Returns `true` on success. |
| `LoRaJP.getChannel()` and `LoRaJP.getFrequencyKHz()` | Read the channel number and center frequency in kHz as signed integers. |
| `LoRaJP.begin()` | Initialize sending and receiving, with the optional timer off. Returns `true` on success. |
| `LoRaJP.setTenfoldPause(enabled)` | Set before `begin()`. Default `false`. [Extend the post-TX pause](#optional-tenfold-pause) for all messages. |
| `LoRaJP.maxPayloadBytes()` | [Configured application byte limit](#payload-limits) after initialization, or a negative error. |
| `LoRaJP.timeUntilSendMs(messageBytes)` | [Check when to try a direct send](#check-the-wait-before-sending). Returns signed milliseconds or a negative error code. |
| `LoRaJP.send("alarm")` | Request one synchronous transmission. Returns `TxResult`. The optional timer never delays this request. |
| `LoRaJP.setSendIntervalMs(60 * 1000)` | After `begin()`, set the timer for `sendIfReady()` in milliseconds. Returns `true` for a valid interval on a ready radio. |
| `LoRaJP.sendIfReady("hello")` | Poll the timer in `loop()`. Returns `true` only on completed local transmission and return to listening. |
| `LoRaJP.saveAirtime()` | With persistence enabled, [save the rolling usage](#save-before-power-off) now. Returns `true` if saved or already current. |
| `LoRaJP.receive()` | Poll once. Returns `true` for a valid W1 message without embedded zero bytes. |
| `LoRaJP.senderId()` and `LoRaJP.message()` | After a successful receive, read the 32-bit ID and NUL-terminated text. Copy the text before the next poll or initialization. |

Set both [ID fields](#station-ids) before `begin()`. Changes take effect at the next initialization. An incomplete or invalid pair makes initialization return `false`. Omit both setters to use the stored automatic ID and listen across networks.

### Manual channel selection

The default is CH37 at 923200 kHz. Use the same channel, bandwidth and modulation on both boards. A change affects only the local radio. Coordinate it in your application. There is no automatic switching on a busy channel or remote notification.

- Before `LoRaJP.begin()`, `LoRaJP.setChannel(38)` validates the selection without accessing hardware. With the default 125 kHz bandwidth and 6 ms sensing, choose an integer from 24 through 38. An invalid selection returns `false`, clears the pending channel and prevents startup until corrected. The getters return zero while the selection is invalid.
- After startup, `true` means the radio is listening on the requested channel. Selecting the same channel leaves reception undisturbed. Invalid input returns `false` and preserves the active channel. A driver fault suspends operation. Check the signed getters for a negative [error code](radio.md#faults) and reinitialize after resolving the cause.
- The getters report the pending selection before startup and the active profile after success. The value represents a configured center frequency. A sketch that calls `begin()` again keeps its last successful selection. Set the channel each boot to override CH37. The library never writes the channel to flash.

Use the [ChannelSelect sketch](../examples/ChannelSelect/ChannelSelect.ino) for an interactive example. Poll for pending data before retuning. A switch can discard an unread packet. It keeps the IDs, network filter, optional sketch timer, required pause, radio period and [rolling airtime history](radio.md#time-and-storage). A later send checks the new channel for activity.

**Full API.** Set `Settings::frequencyKHz` for `Radio::begin`. After initialization, `int16_t Radio::setChannel(int64_t channel)` returns zero on success, `-30005` for an invalid combination or another negative code on failure. `Radio::getChannel()` and `Radio::getFrequencyKHz()` require an active duplex session. Both return `int32_t`. The raw listener stays on its fixed profile.

Use the [ARIB unit number](japan-giteki.md#frequency-sensing-and-timing). With BW250, specify the lower of the two adjacent units. For example, 37 selects units 37 and 38 at 923300 kHz, and `getChannel()` returns 37. The 32/33 pair is excluded. The same frequency, bandwidth and sensing checks apply at initialization and on every change. Selecting a channel never changes the sensing mode.

### Payload limits

Use the [PayloadLimits sketch](../examples/PayloadLimits/PayloadLimits.ino) to compare these signed `int32_t` results after successful initialization. Both count application bytes. Exclude the five-byte W1 header and any terminating NUL. Count UTF-8 bytes, which can exceed the character count.

| Query | Positive | Zero |
| --- | --- | --- |
| `LoRaJP.maxPayloadBytes()` or `Radio::maxPayloadBytes()` | Largest size accepted by `checkPacket` for the active settings, including an explicit radio period. | Never returned for a valid session. |
| `Radio::maxPayloadBytesNow()` | Largest size with no known wait in one snapshot of this radio’s schedule and rolling history. | All valid lengths must wait. |

A negative result is an [error](radio.md#faults). Check it before converting to `size_t`. Query the same shared radio through `WioSX1262JP::Radio` after `LoRaJP.begin()`. A radio-level `periodMs=1000` reduces the standard maximum from 245 to 42 bytes, or to 35 with the optional pause. The sketch timer `setSendIntervalMs()` leaves both queries unchanged.

For a fixed PHY payload of 25 bytes, send exactly 20 application bytes. The live result is 20 or 0 in normal operation. For variable sizes, a live result of 10 can accommodate one whole 8-byte record. Keep the next record intact. A known-size message can use `timeUntilSendMs(n)` directly.

Neither query changes history, reserves a transmission, accesses flash or checks RF. A cold start can leave [earlier usage unknown](radio.md#time-and-storage). A subsequent send rechecks the actual size, history and channel, and may still fail. There is no automatic splitting or truncation.

### Optional tenfold pause

Call `LoRaJP.setTenfoldPause(true)` before `LoRaJP.begin()`, or set `settings.tenfoldPause = true` before `Radio::begin(settings)`. The setting takes effect at the next initialization. An outstanding pause survives reinitialization and channel changes.

On a charged attempt, the radio waits for the longer of `requiredPauseUs` and ten times `reservedUs` from the end of the attempt. Compare `tx.report.minPauseUs` with `tx.report.requiredPauseUs` on that attempt to see whether the option extended the wait. During a pause, `send()` returns `wait` immediately with a report for the proposed packet. The sketch owns any retry. Use `timeUntilSendMs(n)` for time remaining. A busy channel before launch adds no pause. Required pauses and the rolling budget apply even with the option off.

### Check the wait before sending

After a successful `begin()`, pass the number of application **bytes** you intend to send. For text, exclude the terminating zero. The library adds the five W1 bytes. For example, `"hello"` takes five application bytes.

```arduino
const size_t messageBytes = sizeof("hello") - 1;
const int32_t waitMs = LoRaJP.timeUntilSendMs(messageBytes);
```

| Result | What to do |
| --- | --- |
| Positive | Recheck after this many milliseconds, rounded up. Keep handling other events while waiting. |
| Zero | No known timing restriction blocks this length. Call `send()` and check its [result](#send-a-w1-packet). |
| Negative | Keep the value signed. Never pass it to `delay()`. Check the session and [error code](radio.md#faults). For `-30005`, use `checkPacket` with the active settings and length. |

`int32_t Radio::timeUntilSendMs(size_t messageBytes)` provides the same query for binary and text senders. Both forms use the active radio profile and rolling history. They include any radio-level `Settings::periodMs` and ignore the optional `sendIfReady()` timer. A cold boot in RAM + RTC mode can leave earlier usage unknown. See [history coverage](#send-a-w1-packet).

The query returns immediately without sensing the channel, reserving airtime, writing flash or scheduling a transmission. Another packet or a change in length can change the answer. To avoid sampling during a known wait, check the delay before starting a measurement. The real send checks the final bytes and senses the channel when timing allows.

### Optional report timer

The [mixed example](../examples/MixedTraffic/MixedTraffic.ino) uses `sendIfReady("status")` for reports and `send("alarm")` for alerts. Both use one radio and one rolling budget. `receive()` works with or without the timer. For binary packets and a sketch-managed schedule, set `settings.periodMs = 0` before `Radio::begin(settings)`.

- Check `begin()` first. Then set one interval of 1–2,147,483,647 ms. An invalid value disables the timer and returns `false`. A new `begin()` also disables the timer. Changing the interval preserves the time of the last scheduled attempt.
- Call `sendIfReady()` in `loop()`. With no timer or while waiting it returns `false`. There is no background transmission or queue. The first call can try immediately, subject to the startup, airtime, pause and sensing rules.
- C++ evaluates arguments on every call. In `sendIfReady(readSensorText())`, the reader runs even when the timer is off or the next report is a minute away. Pass cached text or handle new readings in the sketch.
- Each eligible call uses the text supplied on that call. A radio `wait` leaves the slot pending. Other outcomes, including `busy` and `budget`, start the interval from completion. A slow loop skips missed slots. An explicit `send()` leaves the timer untouched.
- The timer sets the sketch's cadence. To check whether a repeated packet will fit over an hour, run `checkPacket` with a positive `periodMs`. The shared radio checks each actual request against [live history](radio.md#time-and-storage).

Initialize once per boot and call from one loop. A radio fault stops the helper until reinitialized. Use [SendReceive](../examples/SendReceive/SendReceive.ino) for detailed results and [`Radio::poll`](#receive-a-packet) for arbitrary binary packets.

## Choose the correct byte count

`maxFrameSize` is 255 bytes. A full PHY payload here means the bytes loaded into the modem. Exclude preamble, PHY header and PHY CRC from the byte count. For peer-to-peer (P2P) traffic the library adds a [W1 envelope](radio.md#peer-compatibility) of `headerSize` = 5 bytes. For example, 9 application bytes make a 14-byte PHY payload.

| Call | Input bytes | Timing model |
| --- | --- | --- |
| `Report checkPacket(const Settings& s, size_t applicationBytes)` | 1–250, W1 added once | Hardware reservation and optional periodic schedule. Use before `Radio::send`. |
| `Report checkFrame(const Settings& s)` | `s.payloadBytes`, 1–255 | One ideal frame. Ignores period. |
| `Report check(const Settings& s)` | `s.payloadBytes`, 1–255 | Ideal frame repeated every `s.periodMs`. |
| `Report planUplink(const Settings& s)` | `s.payloadBytes`, 1–255 | One hardware reservation. Ignores period. |
| `Report planUplink(Settings s, size_t phyBytes)` | 1–255, replaces `s.payloadBytes` in the copy | Same reservation for a constructed packet. No W1 framing or network transport. |
| `uint32_t timeOnAirUs(size_t length)` | 1–255, zero result outside range | Airtime in µs for the **default** PHY only. No policy checks. |

These calls do no I/O, read no traffic history and never change the active radio. The [uplink guide](lorawan.md) describes the scope of `planUplink`. There is no public raw transmit function.

## Settings and reports

The numeric fields in `Settings` are signed 32-bit integers. `persistAirtime` and `tenfoldPause` are booleans. See [field units, allowed combinations and defaults](settings.md#inputs). Defaults are `frequencyKHz=923200`, `bandwidthKHz=125`, `powerDbm=8`, `sf=7`, `codingRate=5` (4/5), `preamble=8`, `payloadBytes=0`, `senseUs=6000`, `senseWidthKHz=200`, `busyDbm=-80`, `periodMs=30000`, `nvsWriteIntervalSec=300`, `persistAirtime=false` and `tenfoldPause=false`. Validate user input before narrowing. Pass `applicationBytes` separately to `checkPacket`.

- In P2P mode `periodMs=0` skips the periodic projection and start-to-start timer. The radio always checks burst duration, pause, carrier sense and rolling usage. Negative periods fail. The ideal periodic checker and bench require a positive period.
- `payloadBytes=0` enables variable-length sends. A nonzero value fixes the **outgoing** size including W1 to 6–255. The actual packet must still fit the timing limits. This setting does not filter received packets.
- `senseWidthKHz` declares required coverage. The driver selects a nominal 250 or 500 kHz RX filter. Measure effective coverage on the assembled hardware. Every `busyDbm` value other than −80 is rejected.
- `Report::has(Level)` and `Report::has(Issue)` return `bool`. Iterate from zero up to, excluding, `Issue::count`. Use `Level level(Issue)`, `const char* code(Issue)` and `const char* message(Issue)`. Do not persist `findings` bit positions.
- `Level::error` and `Level::unsupported` block a proposed transmission. Check both and retain every diagnostic. `Level::verify` flags antenna, host, detection and measured emissions. `checkFrame`, `planUplink` and `checkPacket` also flag `schedule`.
- `airtimeUs` estimates RF packet duration. `timeoutTicks` counts 15.625 µs chip ticks. `reservedUs` includes hardware margins. `minPauseUs` is silence after the burst. `hourlyUs` is the periodic projection in µs. Zero can indicate an unavailable result. Never schedule from a failed plan. See [calculation details](settings.md#checking-a-w1-packet-before-sending).

The following native C++17 example checks a proposed packet offline. It lists hardware checks even when the numerical checks pass. Compile with `src/Settings.cpp` and `-Isrc`.

```cpp
#include <WioSX1262JP.h>
#include <cstdio>

int main() {
  using namespace WioSX1262JP;
  Settings s{};
  const auto r = checkPacket(s, 9);
  for (unsigned i = 0; i < static_cast<unsigned>(Issue::count); ++i) {
    const auto issue = static_cast<Issue>(i);
    if (r.has(issue)) std::printf("%s - %s\n", code(issue), message(issue));
  }
  if (r.has(Level::error) || r.has(Level::unsupported)) return 1;
  std::printf("Reserved %lu us\n", static_cast<unsigned long>(r.reservedUs));
  return 0;
}
```

## Hardware lifecycle

Use one task outside interrupts and one hardware role per boot. Once a role owns the device, other roles cannot take over, even after an SPI failure. All three initialization calls return `int16_t`. Zero means success. Check [fault codes](radio.md#faults) on failure.

| Call | Effects |
| --- | --- |
| `Radio::begin(Settings s = {})` | Validate the declared outgoing size or a one-byte application packet, load or create the station ID in NVS, copy the profile and start RX. Invalid reconfiguration suspends the active session. Reinitialization preserves live timing restrictions. |
| `Receiver::begin()` | Listen with the default PHY, without W1 decoding. Repeat to recover a failed listener. |
| `parkForBench()` | Initialize a fitted module and request warm sleep. No RX or TX in this role. RAM simulation does not require this call. |

### Station IDs

Use one initialization call. Check the return value before sending or polling.

| Call | Station ID and receive behavior |
| --- | --- |
| `Radio::begin(settings, 1234, 1)` | Network ID 1234, Device ID 1. Accept W1 messages only from Network ID 1234. |
| `Radio::begin(settings)` or `Radio::begin(settings, nullptr)` | Automatic ID derived from the persistent NVS record. `Radio::begin()` also uses default settings. |
| `Radio::begin(settings, 0x12345678u)` | Caller-assigned ID for this session. Use a different nonzero value for every device. |
| `Radio::begin(settings, &id)` | Copy a `uint32_t` at initialization. The driver keeps no caller pointer. |

Only the three-argument form enables project filtering. Choose each ID in 0–65535, excluding the pair `(0, 0)`. The driver rejects an invalid pair with `-30005`. Network 0 matches only network 0. A matching Network ID neither authenticates the sender nor prevents radio interference.

`stationId(network, device)` returns the 32-bit Station ID or zero for an invalid pair. Use `networkId(frame.station)` and `deviceId(frame.station)` to extract its upper and lower 16 bits. For example, `stationId(1234, 1)` is `0x04D20001`.

For a single explicit integer the range is 1 through `0xFFFFFFFF`. Zero, negative and oversized integers fail with `-30005` and suspend any previous session. Use `nullptr` for automatic assignment. A manual ID is never written over the automatic ID. To reuse a manual ID after a restart, supply it each time. Returning to automatic assignment reuses the stored ID. All modes preserve the same device-wide timing history.

`stationIdBytes` is fixed at 4. `checkPacket` evaluates airtime using the entire modem payload. `Radio::begin` checks manual ID values separately. `Radio::poll` returns the received ID in `Frame::station` even if it differs from the local ID. See [identification and peer matching](japan-giteki.md#station-identification).

### Send a W1 packet

`TxResult Radio::send(const uint8_t* bytes, size_t length)` accepts 1–250 application bytes including embedded zeros. `TxResult Radio::send(const char* text)` accepts a nonempty NUL-terminated string and excludes the terminator. Keep the input readable until return. The call is synchronous and attempts at most one packet. No automatic retry or ACK. RX can miss packets during this [transaction](radio.md#what-each-attempt-does).

Read `TxResult::state` (`TxState`), `report` (`Report`), `error` (`int16_t`) and **`attempted`** (`bool`). A failure before planning can leave the report empty. `attempted=true` means the driver tried to issue `SetTx`. RF may already have occurred, including when the final status is `fault`.

| `TxState` | Meaning and caller action |
| --- | --- |
| `sent` | TxDone and RX recovery succeeded. Delivery is unknown. |
| `rejected` | Inspect the report and fix the buffer, length or settings. |
| `wait` / `budget` | Startup, spacing, period or rolling airtime prevents a new attempt. Use `timeUntilSendMs(length)` to plan the next check for that packet. |
| `busy` / `stale` | Channel activity or an unusable observation prevented launch. A later call senses again. |
| `fault` | Inspect `error` and `attempted`. Resolve the cause before recovery. Never retry blindly. |

For `sent`, `wait`, `budget`, `busy` and `stale`, `tx.airtime.remainingUs` is the known headroom in microseconds **before** this request. Compare it to `tx.report.reservedUs`. A possible transmission consumes the reservation. A busy channel consumes none. Disregard the snapshot on `rejected` or `fault`.

`tx.airtime.historyComplete` is false while part of the rolling hour is unknown. In default RAM + RTC mode a cold boot loses earlier usage. The driver enforces the known portion after a four-second pause. The application must account for missing airtime. If a reset could interrupt traffic, enable recovery **before** the first transmission and on every boot.

Set `settings.persistAirtime = true` before `Radio::begin(settings)` to recover a saved upper bound. Initializing with persistence off erases that bound if present. Reconfiguration preserves live history and quiet time.

NVS updates normally round cumulative usage up to a whole second of airtime. `Settings::nvsWriteIntervalSec` controls only when a high bound may be reduced. Zero also selects RAM and RTC only. The checker rejects negative values with `storageInterval` and never touches flash.

With persistence enabled and a valid upper bound, a cold start requires at least four seconds after modem stop. Only recovery mode waits for an hour of coverage when both the RTC history and the bound are absent. Switching it on mid-session preserves any outstanding gap. During a boot, both the start-to-start interval and the applicable post-TX silence apply. Across deep sleep the sketch schedules its interval. See [timing and recovery](radio.md#time-and-storage).

### Save before power off

Enable `LoRaJP.setAirtimePersistence(true)` before `begin()` on every boot. Stop requesting transmissions and call the following from the normal sketch loop while the board still has power.

```arduino
// Call this once when the application requests shutdown.
bool readyToPowerOff() {
  return LoRaJP.saveAirtime();
}
```

A successful call writes the current rolling charge to NVS or confirms that it is already stored. Do not call it after every packet. Normal sends already protect possible emissions before launch. Any later transmission is accounted for and can raise the saved bound again.

For detail, use `WioSX1262JP::Radio::saveAirtime()` directly. It returns `WioSX1262JP::AirtimeSave`.

| Result | Meaning |
| --- | --- |
| `saved`, `unchanged` | A commit succeeded or the stored amount already matches. The simple API returns `true`. |
| `disabled` | Enable NVS recovery with a positive correction interval before initialization. |
| `incomplete` | Part of the hour is unknown. Saving cannot fill missing history. |
| `busy` | Another radio operation is active. Wait for it to finish. |
| `unavailable` | Initialize the radio or resolve its existing fault. |
| `clockError`, `storageError` | The driver has latched a fault. Check the clock or storage before resuming. |

### Receive a packet

`Result Radio::poll(Frame& out)` strips W1 and returns the nonzero source ID in `out.station`. `Result Receiver::poll(Frame& out)` keeps the full 1–255 bytes and leaves `station=0`. Both check for a pending packet without waiting for one and clear `out` on every result except `received`.

| `Result::event` (`Event`) | Meaning |
| --- | --- |
| `idle` | No pending packet. |
| `received` | Use only `bytes[0..length)`. No text terminator is promised. Check `metricsValid` before reading `rssiDbm` and `snrDb`. |
| `rejected` | Invalid frame or another Network ID when filtering is enabled. RX resumed. |
| `fault` | Inspect `Result::error`. Other events have error zero. |

`Frame` holds `uint8_t bytes[255]`, `size_t length`, `uint32_t station`, `float rssiDbm`, `float snrDb` and `bool metricsValid`. W1 data is plaintext. A persistent station ID is observable and a CRC does not authenticate the sender. The [sender](../examples/SimpleSender/SimpleSender.ino) and [receiver](../examples/SimpleReceiver/SimpleReceiver.ino) use the default PHY. [SendReceive](../examples/SendReceive/SendReceive.ino) also listens between automatic one-minute transmissions.

## RAM simulation

Create a `Bench` instance and call `void begin(Settings s = {})`. Then use `Simulation simulate(const uint8_t* bytes, size_t length, Frame& out)` or `Simulation simulate(const char* text, Frame& out)`. The input represents a full 1–255 byte payload. The text terminator is excluded. No W1 header, SPI, RSSI or hardware reservation is involved.

`invalid` means uninitialized, null, empty or too long. `blocked` means the ideal periodic check or fixed size failed. `waiting` means a full period has not passed since initialization or the last copy. Only `simulated` populates `out`. All other outcomes clear it.
