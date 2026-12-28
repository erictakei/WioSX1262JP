# The Wio radio transaction

Version 0.4.0 provides a real, synchronous half-duplex radio for the B2B kit. The driver owns one device. Use a single loop task outside interrupt handlers. Initialization starts RX. Only `Radio::send` requests RF. No command-line checker, simulator or test fixture can authorize an attempt. Review [Japan-specific evidence](japan-giteki.md) before RF use.

## Peer compatibility

Use the same PHY on both peers. The W1 format uses sync 0x12, explicit header, normal IQ and a two-byte PHY CRC. The table describes the bytes passed to the LoRa modem.

| Offset | Bytes | Value |
| ---: | ---: | --- |
| 0 | 1 | `0xA1`. Bits 7–4 identify the format family (`A`), bits 3–0 the framing version (`1`). |
| 1 | 4 | Nonzero source station ID, little-endian |
| 5 | 1–250 | Application data. The text overload omits the terminating NUL. |

For a project, choose a 16-bit **Network ID** and a 16-bit **Device ID**. Together they form the source Station ID, `(uint32_t(networkId) << 16) | deviceId`. Little-endian encoding puts the Device ID at offsets 1–2 and the Network ID at 3–4. Network 1234 and device 1 give `A1 01 00 D2 04`. No extra bytes are added.

The ID has a fixed width. No bits encode its length or a firmware version. For example, ID `0x12345678` gives the header `A1 78 56 34 12`. Both peers must use the same header version. A single marker byte can also occur in unrelated packets. Validate application data independently.

### Why the station ID occupies four bytes

[ARIB STD-T108 v1.5, Part 2, section 3.6(1), PDF p. 77](https://www.arib.or.jp/english/html/overview/doc/5-STD-T108v1_5-E1.pdf#page=77) requires an identification code of **at least 32 bits when connected to a telecommunications circuit**. Section 3.4.4 separately covers automatic transmission and reception of identification codes. W1 uses the same fixed-width ID for standalone P2P to avoid relying on a shorter code being acceptable.

The serializer always emits four ID bytes, including leading zeros. The common `0xA1` marker selects the protocol, so it contributes zero ID bits. Application bytes also contribute zero ID bits. A three-byte ID would still be 24 bits even in a large frame. Only the airtime calculation uses the total payload size.

Field width alone cannot establish compliance. Review the [identification and matching requirements](japan-giteki.md#station-identification) for the actual system. A locally assigned number can repeat across installations, and `Radio::poll` does not verify a peer relationship.

### Automatic and manual IDs

On first use the driver calls `esp_fill_random` and saves a 64-bit value in NVS. The automatic ID uses its low 32 bits, or its high 32 bits if the low word is zero. The full value identifies the retained sleep record. Erasing NVS causes a new draw. Cloning NVS duplicates the automatic ID.

With [two explicit fields](api.md#station-ids), `Radio::poll` rejects different Network IDs before exposing the application data. A single manual 32-bit ID or an automatic ID leaves filtering off. IDs are visible to anyone listening on the same channel.

An ID selection applies to the current session. It cannot bypass a storage failure, start a fresh airtime budget or shorten the wait after transmission. See [station identification](japan-giteki.md#station-identification).

`Radio::poll` strips the envelope, rejects malformed frames and returns the source in `Frame::station`. This identifier may be observed across reboots and may collide. It provides no proof of identity. Use `Receiver::poll` for raw frames with the envelope in place. W1 framing is specific to P2P. A [network adapter](lorawan.md) must use its own protocol framing.

Both listeners follow [RadioLib 7.7.1's header IRQ handling](https://github.com/jgromes/RadioLib/blob/7.7.1/src/modules/SX126x/SX126x.cpp#L546-L552). A previous HeaderErr can remain set when the next packet has HeaderValid and RxDone. In that case the driver still checks for timeout, payload CRC errors, CRC presence and the configured coding rate before accepting data.

## What each attempt does

1. Copy settings at `Radio::begin`. Validate the configured PHY and a minimum-size packet, or the declared fixed size. Set the chosen dBm directly with the SX1262 PA optimization table disabled. Invalid reconfiguration suspends sending until a valid initialization.
2. Recalculate from the caller's actual byte count. Check the frequency, occupied units, power, sensing, modulation, burst, pause and any configured period. Apply the [hardware reservation](settings.md) to time limits. Reject invalid inputs before reading the buffer. Check the shared airtime history and the earliest allowed start before measuring the channel.
3. With GPIO38 HIGH, enter RX on the same center frequency. Select the 250 or 500 kHz **receive** filter for one or two units respectively. Allow 1.5 ms for settling, then sample instantaneous RSSI via checked SPI. Count from the first completed sample. Sense for at least 128 µs and for the full requested dwell. The fixed threshold is −80 dBm. With `GetRssiInst` in negative half-dBm units, raw 160 is busy and 161 is below threshold. An invalid sample, busy reading, RX interrupt or clock error prevents the attempt. Reject gaps longer than the smaller of 500 µs and the requested dwell. Reject a short observation that reaches 5 ms.
4. Enter `STDBY_XOSC` directly from RX to keep the [TCXO running](https://cdn.sparkfun.com/assets/6/b/5/1/4/SX1262_datasheet.pdf#page=82). Restore the selected 125 or 250 kHz modulation. Compare the driver's predicted airtime against the independent integer calculation. Stage the exact bytes. Drive GPIO38 LOW before TX with chip DIO2 enabled. Refuse an observation over 5 ms old or an asserted BUSY or DIO1 line before SetTx. Each subsequent call must sense afresh. This age check is a local engineering choice. It imposes no wait.
5. [RadioLib 7.7.1 staging](https://github.com/jgromes/RadioLib/blob/7.7.1/src/modules/SX126x/SX126x.cpp#L994-L1102) prepares the FIFO and IRQ. Its stock launch requests no timeout. The driver instead issues a finite [SX1262 SetTx command](https://cdn.sparkfun.com/assets/6/b/5/1/4/SX1262_datasheet.pdf#page=69). The final SPI write skips the extra wait and subsequent status transaction. Invalidate the retained wake credit before issuing the command. If SPI returns after the observation expired, stop the transaction and account for possible RF. A post-write check cannot prevent an emission already in progress. Completion requires DIO1 and a checked TxDone IRQ before the host deadline. Never infer delivery from TxDone.
6. Account for a possible emission even on a write, IRQ or recovery error. Stop the modem, restore the receive filter, clear IRQs and return to RX. A failed transaction latches an error and leaves GPIO38 LOW. There are no automatic retries.

The receiver may miss packets during reconfiguration, sensing, sending and recovery. Poll for pending packets before sending. A reset, task preemption or a blocked SPI bus can affect timing. The sample cadence, filter response, timeout margin and switch sequence require measurements. A nominal 250/500 kHz filter does **not** establish the specified 200/400 kHz carrier-sense bandwidth or the threshold at the antenna.

## Time and storage

One ledger covers this radio across channels, IDs and calls to `begin`. Each possible emission costs its full timeout reservation. An uncertain transmission can end as late as one more reservation after the last observation. Charge at that latest end. Every request must respect the [applicable pause](japan-giteki.md#frequency-sensing-and-timing) from the end. A positive `periodMs` also enforces spacing from launch. Use `LoRaJP.begin()` or `settings.periodMs = 0` for a mix of timed and event-driven traffic. Each request is charged independently regardless of its trigger. Across deep sleep the sketch schedules the application interval.

### Cumulative airtime and flash writes

The live RAM ledger uses microseconds. It keeps each minute that overlaps the rolling hour. Keeping the oldest partial minute can delay availability by up to one minute. Each request supplies its own full timeout charge R. Neither packet count nor the configured period determines the size of a flash update.

1. Sum live usage U, including any unexpired amount recovered after a reset. If U + R exceeds the [360-second device budget](japan-giteki.md#how-the-library-applies-the-evidence), return `budget` without sensing or writing. Equality fits.
2. With persistence enabled, ensure NVS covers U + R **before sensing**. Normally round that sum up to the next whole second, capped at 360 seconds. Complete the write and commit before proceeding. Keep flash work out of the gap between sensing and SetTx.
3. A cold boot counts the entire saved amount as used. While this is the only outstanding usage, extend the bound by exactly the current charge when necessary. This avoids adding a whole second on every one-packet boot. Once a new charge is live, ordinary steps resume.
4. Reuse a sufficient bound. To avoid repeated rewrites around a boundary, lower it only on an eligible request after the correction cooldown, when at least two whole steps can be released or all live usage has expired. There is no idle timer.
5. A known pre-launch denial such as a busy channel consumes no live airtime. A possible emission costs R even on a timeout. Unused flash headroom never reduces the live budget during uninterrupted operation.

`nvsWriteIntervalSec` sets the cooldown after a write for **downward corrections only**. The default is 300 seconds. Raising the bound takes priority even during that time. A negative input fails validation. The one-second step and correction policy are storage choices, independent of the operating limits.

### What a restart can cost

The [history tests](../test/history.cpp) use 20 application bytes at the default PHY, with 68,704 µs charged per attempt. The first 14 charges total less than one second of airtime. The 15th requires a two-second bound. After startup, transmitting every 30 seconds produces the following simulated counts.

| Airtime storage | First hour, 120 sends | First day, 2,880 sends |
| --- | ---: | ---: |
| NVS enabled | 9 updates | 9 updates |
| RAM and RTC only | 0 updates | 0 updates |

These are logical airtime updates, excluding identity and cleanup. [ESP-IDF NVS](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/storage/nvs_flash.html) manages physical writes and erases. The counts exclude explicit shutdown saves and cannot predict flash lifetime.

The [power-loss tests](../test/airtime_storage.cpp) interrupt 360 single-packet boots after a possible launch. The total packet charge is 24.733440 seconds. The stored bound reaches 25.664736 seconds, with one update on each boot. Rounding every boot to a full second would reach 360 seconds.

The rounding error of a new whole-second update is under one second. **The total overcount after restart can be larger.** Old peaks can remain in flash during idle time. A busy attempt can leave unused headroom. The tests reproduce a pre-launch denial at the budget boundary. The packet still fits in RAM, but a cold restart must treat the saved 360 seconds as spent. Multiple launches between resets can add rounding on each boot. Without a trusted clock, repeated cold boots can keep extending the recovery window. A full bound requires an uninterrupted hour of known radio silence before another attempt. Prefer deep sleep when the device wakes frequently.

### Saving just before power loss

`LoRaJP.saveAirtime()` calls `Radio::saveAirtime()` under the same exclusive guard as transmission. This prevents a save from reducing a pre-launch bound while a packet could still go out. Use it once after the last send when power will remain available through the NVS commit. See [return values](api.md#save-before-power-off).

The manual operation skips the automatic correction cooldown and whole-second rounding. It saves the full rolling charge, including unexpired recovered usage, conservative minute buckets and hardware timeout margins. It leaves RAM charges, pause deadlines and the timer intact. For example, one `hello` can raise the automatic bound to 1,000,000 µs. A shutdown save with only that packet in history records 48,219 µs.

An unchanged amount skips the write. A verified zero after a covered idle hour is recoverable. A missing record or a partial hour cannot establish zero. The caller cannot submit a number or clear live usage. An interrupted shutdown can still leave the higher automatic bound in effect. [Offline tests](../test/save_airtime.cpp) exercise these boundaries.

### RAM and RTC only

**Default mode.** A power cut or an ordinary reset loses airtime history. The four-second cold guard covers only the pause after a possible earlier transmission. The sketch must account for any missing usage in the rolling hour. To retain an upper bound across power loss, set `LoRaJP.setAirtimePersistence(true)` or `settings.persistAirtime = true` before initialization on every boot. A zero `nvsWriteIntervalSec` disables saving even if the switch is on.

The driver checks storage after validating settings at `Radio::begin`, including calls made through `LoRaJP.begin()`. Setters alone have no storage effects. In RAM and RTC mode it erases `wiolorajp/air_v1` if present without using it to restore airtime. This prevents a future boot from relying on an obsolete bound. It keeps the identity in `wiolorajp/ledger` and clears any embedded usage once. A missing identity is generated and saved once. Repeated initialization with empty history performs no write. A storage fault can still prevent initialization. The raw listener and offline tools do not touch these keys.

| Available history | Behavior after the modem stops |
| --- | --- |
| Valid deep-sleep snapshot | Restore the rolling buckets, recovered amount and pause. Credit conservative elapsed ticks. |
| Valid NVS bound only, persistence enabled | Wait at least four seconds for the longest possible preceding pause. Count the full bound as used for one hour. |
| No valid snapshot, RAM + RTC only | After four seconds check requests using known usage. Report incomplete history until one hour is covered. |
| No valid snapshot or bound, persistence enabled | Receive only until one full hour is covered. Time with the power off earns no credit. |
| Repeated valid initialization | Keep RAM history and outstanding deadlines across mode changes. Re-enabling persistence covers live usage before the next possible TX. |
| Storage failure | No TX. A failed write or commit latches a storage fault for the boot. |

A valid RTC snapshot preserves any incomplete window. Enabling recovery during that window waits out the missing part, even after a sleep. The pre-request snapshot in `TxResult::airtime` exposes known headroom and whether the window is covered. A recovered upper bound counts as coverage and can overstate usage.

The waiting periods are recovery safeguards. They are independent of the sketch's send interval. No driver can restore unknown usage from other firmware or an old flash backup. Use one radio owner and never roll back the NVS data.

The [retained RTC record](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/system/sleep_modes.html) has complementary bytes and a version marker. Invalidate it before SetTx. Publish a new snapshot after confirmed completion or initialization. Only a deep-sleep wake with the matching station, valid contents, expected clock source and nondecreasing ticks can restore it. The driver drops a partial tick and credits 4 µs per tick, assuming the [internal slow RC clock](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/peripherals/clk_tree.html) stays below 250 kHz. Verify that margin on hardware. Keep the same RTC source.

## Faults

| Code | Meaning |
| ---: | --- |
| −30001 | Conflicting owner or concurrent operation |
| −30002 | Role unavailable |
| −30003 | SPI initialization failure |
| −30004 | Unexpected RX IRQ |
| −30005 | Invalid profile, manual station ID or packet length for the active profile. Check the ID separately from `checkPacket`. |
| −30006 | Invalid or non-monotonic clock |
| −30007 | Station identity or persistent storage unavailable |
| −30008 | Invalid RSSI sample |
| −30009 | Invalid timeout or driver airtime mismatch |
| −30010 | Missing, late or inconsistent TxDone |
| −30011 | SetTx write returned too late. Possible RF, no automatic retry. |

Other driver errors retain the underlying RadioLib code. Preserve `attempted` when handling errors. A later fault during RX recovery can occur after an actual transmission.
