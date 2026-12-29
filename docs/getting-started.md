# Send and receive your first packet

**English** | [日本語](getting-started.ja.md) | [README](../README.md) | [Installation](../README.md#installation)

Use two kits with their supplied LoRa antennas. **The sender transmits automatically.** Review the [Japanese operating limits](#japanese-operating-limits) and [startup rules](radio.md#time-and-storage) before uploading. Start the [receiver](#receiver) first.

In Arduino IDE, choose **File → Examples → WioSX1262JP** and open a sketch for each board. Set Serial Monitor to 115200 baud. [Browse the examples by task](#choose-an-example).

## Choose IDs for your project

You can choose both numbers. Use the **same Network ID** on boards that should communicate. Give each board a **different Device ID** within that network. To run a second project nearby, pick a different Network ID. You can reuse Device IDs across projects.

| Project | Network ID | Sender Device ID | Receiver Device ID |
| --- | ---: | ---: | ---: |
| Weather station | 1234 | 1 | 2 |
| Garden lights | 4321 | 1 | 2 |

Each number can be 0–65535. Only the pair `(0, 0)` is reserved. Set both IDs before initialization. The receiver ignores messages from other networks. All projects still share the radio channel, and anyone listening can read or copy these IDs.

## Sender

Open [SimpleSender.ino](../examples/SimpleSender/SimpleSender.ino). Change `"hello"` to your message.

Call `LoRaJP.begin()` once in `setup()`. `LoRaJP.send("hello").state` gives the result of this attempt. During startup it is `wait`, so nothing has gone out yet. The sketch checks again after 100 milliseconds. Once the radio can try, the sketch waits a full minute after each attempt, even if the channel was busy.

| Startup condition | Earliest channel check, subject to available airtime |
| --- | --- |
| Complete deep-sleep history | When the remaining post-TX pause expires. |
| Cold start with NVS history enabled and a valid bound | At least four seconds after modem stop. The full bound counts for an hour, which may leave too little for this packet. |
| Default RAM + RTC, no valid snapshot | Four seconds after modem stop. **Usage before power loss is unknown.** |
| NVS enabled, no valid snapshot or saved bound | One hour after modem stop, including first use. The device can receive while waiting. |

A partial RTC snapshot preserves the remaining gap. **If power can fail during use**, [enable NVS recovery](#keep-airtime-history-across-power-loss) before the first initialization on every boot or account for earlier transmissions in your application. The default can only enforce the hourly budget for known history.

```arduino
// Attach the LoRa antenna. Send "hello" to SimpleReceiver once a minute.
#include <WioSX1262JP.h>
using WioSX1262JP::TxState;

void setup() {
  Serial.begin(115200);
  // Match the receiver's Network ID. Give each board its own Device ID.
  LoRaJP.setNetworkId(1234);
  LoRaJP.setDeviceId(1);
  if (!LoRaJP.begin()) Serial.println("Check the radio connection and restart");
}

void loop() {
  TxState result = LoRaJP.send("hello").state;
  if (result == TxState::sent) Serial.println("Sent");
  if (result == TxState::busy) Serial.println("Channel busy");
  // Check again in 0.1 seconds during startup. After each attempt, wait a minute.
  if (result == TxState::wait) delay(100);
  else delay(60000);
}
```

The `using` line lets you write `TxState::sent` for a successful transmission. `Sent` means the sender finished transmitting. Look for `hello` on the receiver to confirm delivery. The `60000` in `delay(60000)` is one minute in milliseconds. The sketch pauses during that time. See [all send results](#sending-a-packet) for errors the short example does not print.

## Sensor events and mixed traffic

In [PeriodicSensor.ino](../examples/PeriodicSensor/PeriodicSensor.ino), connect the analog sensor output to input pin `A0`. The sketch sends the raw number that `analogRead(A0)` returns for the sensor voltage. Leading zeros turn 219 into `00219`. This gives the sketch a fixed length of five bytes before it reads the sensor.

**Check the wait before measuring so the reading stays fresh.** The 5 in `timeUntilSendMs(5)` is the message length in bytes. If the radio returns `3000` during startup, the sketch waits three seconds and checks again. On zero, it samples once. Only `send()` checks whether the channel is clear.

A negative wait is an error. For example, `-30002` means the radio is unavailable. The sketch skips measurement and waits a minute before checking again. If startup failed, check the connections and restart the board.

`value.c_str()` passes the five digits to `send()` as text. If the channel is busy, the sketch drops that reading. It waits a minute after each attempt and takes a fresh reading next time.

[MixedTraffic.ino](../examples/MixedTraffic/MixedTraffic.ino) sends `status` once a minute. Type `!` in Serial Monitor to give `alarm` priority over the next report. An alert leaves the next scheduled status time unchanged. Both use `send()` and share one rolling airtime budget.

## Receiver

Open [SimpleReceiver.ino](../examples/SimpleReceiver/SimpleReceiver.ino). Serial Monitor shows the sender’s full Station ID in hexadecimal and the message. Expect `4D20001  hello` from SimpleSender (Device ID 1) or `4D20005  hello` from the README sender (Device ID 5). The receiver sends no reply.

```arduino
// Read text from SimpleSender. Expect "4D20001  hello" in Serial Monitor at 115200 baud.
#include <WioSX1262JP.h>

void setup() {
  Serial.begin(115200);
  LoRaJP.setNetworkId(1234);  // Same network as the sender.
  LoRaJP.setDeviceId(2);      // Each board needs its own ID.
  if (!LoRaJP.begin()) Serial.println("Check the radio connection and restart");
}

void loop() {
  // Read the text only when a new message arrives from our network.
  if (LoRaJP.receive()) {
    Serial.print(LoRaJP.senderId(), HEX);  // Network and device IDs combined in hexadecimal.
    Serial.print("  ");
    Serial.println(LoRaJP.message());
  }
  delay(1);  // Check again in one millisecond.
}
```

The [five-byte W1 header](radio.md#peer-compatibility) carries one format byte and a 32-bit Station ID. Network ID 1234 (`0x04D2`) and Device ID 1 (`0x0001`) give `0x04D20001`. See the [full API](api.md#station-ids) for binary data, automatic IDs and diagnostics.

## Choose a channel

Both kits start on CH37 (923.2 MHz). To switch to CH38, insert these lines just before `LoRaJP.begin()` in **both** sketches.

```arduino
// Choose the same channel on both boards. CH38 is 923.4 MHz.
if (!LoRaJP.setChannel(38)) {
  Serial.println("Invalid channel");
  return;
}
```

After startup, call [`LoRaJP.setChannel(38)`](api.md#manual-channel-selection) alone and check its result. It retunes this board and resumes listening. Coordinate the change with the other peer. Neither a Network ID nor a busy channel makes the library switch automatically.

## Japanese operating limits

WioSX1262JP checks each configuration against Seeed Studio’s stated parameters and the applicable ARIB timing and channel combinations. The default is **923.2 MHz, 125 kHz, SF7, CR 4/5, 8 dBm**. Carrier sensing uses a fixed **−80 dBm** threshold. Seeed specifies at least **128 µs** of sensing. The library defaults to **6 ms**.

| What to check | Reference |
| --- | --- |
| Module marking, antenna, power and certified frequencies | [Giteki certificate and hardware scope](japan-giteki.md#match-the-actual-hardware) |
| Seeed Studio’s guidance on the supplied kit and RF test conditions | [Summary of Seeed’s technical guidance](japan-giteki.md#what-seeed-support-explained) |
| Parameter values and how the driver checks them | [Seeed limits and enforcement](japan-giteki.md#how-the-library-applies-the-evidence) |
| Which channels, bandwidths, sensing times, burst lengths and pauses work together | [ARIB STD-T108 combinations and hourly limits](japan-giteki.md#frequency-sensing-and-timing) |
| Station ID length and connection to a telecommunications circuit | [Identification requirements](japan-giteki.md#station-identification) |

For `hello`, 5 application bytes plus 5 header bytes give **41.216 ms** of estimated airtime. The driver reserves **48.219 ms** per attempt, about **2.89 s** for 60 attempts. Changing the payload or radio settings changes the estimate. The driver also requires **50 ms** of silence after a successful `hello` transmission. That pause fits inside the example’s 60-second interval. The library checks the rolling airtime budget independently of the sketch timer. [Check the example offline](#optional-offline-settings-check).

Software checks alone cannot establish conformity of the assembled device. Review [the hardware checklist](japan-giteki.md#b2b-hardware-and-deployment-checks).

## Choose an example

Start the receiver before trying a sender. If you store airtime across restarts, [check how the new sketch handles saved history](#keep-airtime-history-across-power-loss) before switching examples.

| Example | Radio use | What to try |
| --- | --- | --- |
| [SimpleReceiver](../examples/SimpleReceiver/SimpleReceiver.ino) | Receive | Start here. Look for `4D20001  hello` from SimpleSender in Serial Monitor. |
| [SimpleSender](../examples/SimpleSender/SimpleSender.ino) | Send | Try `hello` after startup and once a minute after that. |
| [PeriodicSensor](../examples/PeriodicSensor/PeriodicSensor.ino) | Send | Read an analog sensor on input pin `A0` just before sending. Wait a minute after each attempt. |
| [MixedTraffic](../examples/MixedTraffic/MixedTraffic.ino) | Send | Send `status` once a minute. Enter `!` in Serial Monitor to request `alarm` at any time. |
| [SendReceive](../examples/SendReceive/SendReceive.ino) | Send and receive | Send `hello` once a minute and display incoming text in Serial Monitor between attempts. |
| [ChannelSelect](../examples/ChannelSelect/ChannelSelect.ino) | Receive | Type `1` for CH37 or `2` for CH38 in Serial Monitor. Match the sender’s channel. |
| [ReceiveOnly](../examples/ReceiveOnly/ReceiveOnly.ino) | Receive | Show packet length and signal quality. Message contents stay hidden. |
| [PayloadLimits](../examples/PayloadLimits/PayloadLimits.ino) | No transmission | Count how many 8-byte readings fit now. Keeps saved airtime. Without history the count can stay zero for an hour. |
| [CheckSettings](../examples/CheckSettings/CheckSettings.ino) | No radio | Compare the default 8 dBm with an invalid 14 dBm setting every five seconds. |
| [Bench](../examples/Bench/Bench.ino) | No radio | Estimate airtime for a text message in memory every 30 seconds. |
| [SensorLoopback](../examples/SensorLoopback/SensorLoopback.ino) | No radio | Pack two readings into six bytes. Decode the copy to recover 23.5 °C and 3810 mV. |

To compile an example from the library root with Arduino CLI, use the following commands with the board platform installed.

```sh
arduino-cli lib install RadioLib@7.7.1
arduino-cli compile --fqbn esp32:esp32:XIAO_ESP32S3 --library "$PWD" examples/SendReceive
```

## API

[API reference](api.md) · [Settings reference](settings.md) · [AI-assisted development](ai.md) · [LoRaWAN uplink checks](lorawan.md)

Include `<WioSX1262JP.h>` for both APIs. Use `LoRaJP` for [scheduled or on-demand text messages](api.md#simple-arduino-sketches) or `WioSX1262JP::Radio` for binary packets and detailed results. See the [API reference](api.md) for byte counts, return values and recovery behavior.

| Function | Contract |
| --- | --- |
| `Radio::begin(settings)` | Initialize a half-duplex radio with a copy of a validated profile. The default argument uses 923.2 MHz, BW125, SF7, CR 4/5 and 8 dBm. Zero means listening. |
| `Radio::send(bytes, length)` or `Radio::send(text)` | Make a single synchronous attempt with a new energy check. Returns `TxResult`. No automatic retries or acknowledgements. |
| `Radio::begin(settings, networkId, deviceId)` | Set both parts of the Station ID. Accept W1 messages only from the same Network ID. |
| `Radio::begin(settings, stationId)` | Omit the ID or pass `nullptr` to use the persistent automatic ID. A unique integer from 1 to `0xFFFFFFFF` overrides it for this session. Neither form filters by network. See [station IDs](api.md#station-ids). |
| `Radio::poll(frame)` | Receive a W1 packet and extract its station ID and application bytes. |
| `checkPacket(settings, applicationBytes)` | Review precisely the P2P frame size and reserved airtime used by `send`. Does not sample the channel or inspect live history. |
| `planUplink(settings, phyBytes)` | Plan a complete PHY packet for a future network adapter. No W1 header or fixed period is assumed. |
| `checkFrame(settings)` | Check one complete LoRa frame using [the shared Japanese checks](settings.md#single-frame-checks-for-other-libraries). Leaves schedule verification open. |
| `check(settings)` | Evaluate a hypothetical periodic stream. Returns all applicable issues. Does not change the receiver. |
| `timeOnAirUs(length)` | Estimate the fixed profile's packet duration. Zero for a length outside 1–255 bytes. |
| `Receiver::begin()` | Initialize the B2B receiver. Zero means listening. Repeating a successful call is harmless. |
| `Receiver::poll(frame)` | Check DIO1 without waiting for the next packet. Returns `idle`, `received`, `rejected` or `fault`. Only `received` populates the frame. |
| `parkForBench()` | For a fitted radio, initialize it and request warm sleep. Check the return code. This role and RX are mutually exclusive until restart. |
| `Bench::begin(settings)` | Start a local simulation timer. No access to the Wio module. |
| `Bench::simulate(bytes, length, out)` or `Bench::simulate(text, out)` | Copy a binary buffer or NUL-terminated string into RAM. Results are `invalid`, `waiting`, `blocked` and `simulated`. No terminator is copied. |

The raw `Receiver` uses **923.2 MHz, BW125, SF7, CR 4/5, sync 0x12, explicit header, CRC**, with preamble 8 configured. It accepts 1–255 bytes. Inspect `frame.length` before reading `frame.bytes`. Treat data as untrusted binary. Check `metricsValid` before using `rssiDbm` and `snrDb`. A CRC cannot authenticate a sender.

The receiver briefly pauses to snapshot each packet and then resumes listening. Closely spaced packets can be missed. Use one polling task outside interrupts. On a fault, inspect `result.error` and retry initialization after a delay. See [fault codes](radio.md#faults) for library errors −30001 through −30011 and underlying RadioLib errors.

The radio roles are mutually exclusive until restart. The RAM bench uses the chosen period and the ideal frame model. It never accesses the radio.

## Sending a packet

Use [SendReceive](../examples/SendReceive/SendReceive.ino) to keep receiving text between transmissions. The [startup rules](radio.md#time-and-storage) apply to every sender. Each call to `send` can transmit once. Check the result before scheduling any further work.

```cpp
// Send all three bytes. A zero in the middle is part of the data.
const uint8_t data[] = { 0x01, 0x00, 0x02 };
WioSX1262JP::TxResult tx = WioSX1262JP::Radio::send(data, sizeof(data));
if (tx.state == WioSX1262JP::TxState::sent) {
  Serial.println("Sent three bytes. Check delivery on the receiver.");
}
```

| Result | How to handle it |
| --- | --- |
| `sent` | The radio reported TxDone and RX was restored. Delivery is unknown. |
| `rejected` | Read `tx.report` and correct the length, profile or period. |
| `busy`, `stale` | The channel was busy or the observation expired. A later call must sense again. |
| `wait`, `budget` | The startup guard, interval, post-TX silence or device’s rolling budget prevents another attempt. |
| `fault` | Inspect `tx.error` and `tx.attempted`. If attempted, the packet may already be on air. Resolve the fault before reinitializing. |

### How much data fits?

After `LoRaJP.begin()` succeeds, count **application bytes**. W1 adds five bytes automatically. For a UTF-8 string, `strlen(text)` counts bytes and leaves out the terminator. The library never splits or truncates a packet.

| Question | Call | Example with the default settings |
| --- | --- | --- |
| How big can a packet be? | `LoRaJP.maxPayloadBytes()` | 245 bytes, even during startup. |
| How long should I wait for my 20 bytes? | `LoRaJP.timeUntilSendMs(20)` | 0 means you can try. A positive value is milliseconds to recheck. |
| How many bytes could I try right now? (advanced) | `WioSX1262JP::Radio::maxPayloadBytesNow()` | 0 means wait. Near the hourly limit a smaller packet may still fit. |

Keep all three results in `int32_t`. Negative values are errors. The queries neither reserve airtime nor sense the channel. Always check the result of `send()`. See [PayloadLimits](../examples/PayloadLimits/PayloadLimits.ino) for a complete sketch.

### Optional 10× pause

Call `LoRaJP.setTenfoldPause(true)` **before** `LoRaJP.begin()` to wait at least ten times each packet’s charged duration after transmission. During a pause, `send()` returns `TxState::wait` immediately. Keep any pending alert in your sketch and retry later. The option defaults to off. Required pauses and hourly accounting stay active in both modes.

For 20 application bytes at the default settings, the radio charges 68.704 ms. Enabling the option extends the post-TX pause from 50 ms to 687.040 ms. [Compare both settings in the planner](planner.md#payload-limits-and-the-optional-pause).

### Keep airtime history across power loss

**RAM + RTC is the default.** A valid deep-sleep wake retains recent usage and quiet time. Power loss or an ordinary reset loses that history. Without a snapshot, the four-second startup guard covers the preceding pause only. The application must account for any earlier airtime.

For recovery after power loss, call `LoRaJP.setAirtimePersistence(true)` before initialization on every boot. With the full API, set `settings.persistAirtime = true` before `Radio::begin(settings)`. Keep a positive `nvsWriteIntervalSec`. Initializing with persistence disabled **clears any saved airtime** and retains the automatic station ID.

NVS stores an upper bound on cumulative airtime, normally in one-second steps. The driver raises it before sensing when necessary. A cold boot with 9 seconds saved starts with at most 351 seconds left. If both RTC history and the NVS bound are missing, this mode waits an hour. See [write counts and recovery](radio.md#time-and-storage).

**Before a planned shutdown**, stop requesting packets and call `LoRaJP.saveAirtime()` while power is stable. With NVS enabled, this saves the current rolling charge, including any recovered usage. It returns `true` if committed or already current. If it returns `false`, [check why](api.md#save-before-power-off) before switching off. Calling it after every packet can increase flash wear.

The [radio notes](radio.md) specify wire compatibility, fault codes, nonvolatile storage and timing. W1 frames carry an observable station identifier and plaintext application data. A CRC and identifier do not authenticate the sender.

## Plan a deployment

Enter your packet sizes and timing in the [planner](https://erictakei.github.io/WioSX1262JP/) to check for delays and hourly limits. Combine periodic and event-driven messages, check the byte limit at each request and generate an Arduino example with the chosen pause setting. The generated `TrafficPlan.ino` uses the ESP32 clock to replay the requested times once after startup. It stops at the requested count or on a busy channel. For ongoing reports timed from the start of each attempt, see the `millis()` timer in [SendReceive](../examples/SendReceive/SendReceive.ino). The [planner guide](planner.md) explains the results and how to build a local copy.

## Optional offline settings check

From a checkout on a POSIX system with a C++17 compiler, run the same checker used on Arduino.

```sh
./tools/check applicationBytes=5 periodMs=60000
```

Check the reported hardware and schedule findings. A proposal with excessive power or incorrect channel spacing returns diagnostics and a nonzero exit code.

```sh
./tools/check payloadBytes=20 powerDbm=14 frequencyKHz=923300
```

## Development

Run `./test/run.sh` for offline tests with a C++17 compiler and Python 3. Set `RADIOLIB_SRC` to the absolute path of RadioLib 7.7.1’s `src` directory to include the compile-only LoRaWAN probe. Keep [the operating conditions and hardware checklist](japan-giteki.md) with any assessment of an actual device. This project is independent of Seeed Studio, Kiwa and RadioLib.

For an independent timing comparison, optionally build the pinned RadioLib archive with CMake and use a C++20 compiler. The [comparison test](../test/phy_timing.cpp) calls the real SX1262 airtime calculation without initializing a bus. It covers 171,360 combinations of lengths, bandwidths, timing regimes, spreading factors, coding rates and preambles. Matching calculations do not verify physical airtime.

```sh
radio=/absolute/path/to/RadioLib-7.7.1
build=$(mktemp -d)
cmake -S "$radio" -B "$build"
cmake --build "$build"
RADIOLIB_SRC="$radio/src" RADIOLIB_ARCHIVE="$build/libRadioLib.a" ./test/run.sh
```
