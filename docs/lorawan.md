# Checking LoRaWAN uplink parameters

`WioSX1262JP` checks the radio settings and size of a complete uplink frame. The [Arduino test fixture](../test/fixtures/WioLoRaWANJP/src/WioLoRaWANJP.h) calls these checks without transmitting. The library does not implement a LoRaWAN stack, join a network or schedule receive windows.

## Frame length and settings

The P2P and uplink calculations share [the same C++ checks](../src/Settings.cpp). `checkFrame` reviews one LoRa packet with an explicit header and CRC. It always flags missing schedule evidence. It cannot establish that a sequence of frames or a network plan is acceptable. Use `planUplink(settings, phyBytes)` to add driver constraints and the finite TX reservation. The direct LoRa `checkPacket` adds W1 framing and a periodic projection. Use the full PHYPayload length for an uplink, including the MAC header, options and MIC.

## Compile the test fixture

The [Arduino dependency specification](https://docs.arduino.cc/arduino-cli/library-specification/#version-constraints) supports an exact version such as `depends=WioSX1262JP (=0.4.0)`. The local fixture demonstrates that relationship. For local checkouts provide both source directories explicitly. This does not require a public release.

```sh
consumer="$PWD/test/fixtures/WioLoRaWANJP"
arduino-cli compile --fqbn esp32:esp32:XIAO_ESP32S3 \
  --library "$PWD" --library "$consumer" "$consumer/examples/ReviewUplink"
```

The [sketch](../test/fixtures/WioLoRaWANJP/examples/ReviewUplink/ReviewUplink.ino) includes only the adapter header. The [native test](../test/wan_consumer.cpp) checks shared findings and verifies that P2P-only diagnostics stay out of the uplink report. The test fixture lives outside `src` and is never a dependency of direct LoRa sketches.

Do not pass the P2P receiver or `Bench` to the node. P2P uses a private sync word and W1 framing. LoRaWAN needs different framing, downlink polarity, data rates and channel selection. The periodic P2P estimate cannot account for network-driven traffic.

## What the RadioLib probe establishes

[LoRaWANNode](https://github.com/jgromes/RadioLib/blob/7.7.1/src/protocols/LoRaWAN/LoRaWAN.h#L551-L561) accepts a `PhysicalLayer*`. [PhysicalLayer](https://github.com/jgromes/RadioLib/blob/7.7.1/src/protocols/PhysicalLayer/PhysicalLayer.h#L938-L949) exposes virtual mode staging and launch. [The compile probe](../test/lorawan_compile.cpp) checks constructor compatibility with an SX1262 subclass and five overrides. It rejects those calls. It has no runtime use and does not establish that every RF path is intercepted.

```sh
RADIOLIB_SRC=/absolute/path/to/RadioLib/src ./test/run.sh
```

[Data attempts](https://github.com/jgromes/RadioLib/blob/7.7.1/src/protocols/LoRaWAN/LoRaWAN.cpp#L173-L226) and [join requests](https://github.com/jgromes/RadioLib/blob/7.7.1/src/protocols/LoRaWAN/LoRaWAN.cpp#L982-L996) reach [transmitUplink](https://github.com/jgromes/RadioLib/blob/7.7.1/src/protocols/LoRaWAN/LoRaWAN.cpp#L1475-L1554). It sets PHY properties, stages TX, may wait, then launches. Wrapping `transmit()` or checking only the sketch's payload misses this path. A channel check at staging can expire during the wait. The stack also stages and launches [receive windows](https://github.com/jgromes/RadioLib/blob/7.7.1/src/protocols/LoRaWAN/LoRaWAN.cpp#L1580-L1631).

## Why selecting AS923 is insufficient

- [LoRa Alliance RP002-1.0.5 section 3.10.2, page 75](https://read.uberflip.com/i/1540208-rp002-1-0-5-lorawan-regional-parameters/74) requires LBT in Japan under ARIB STD-T108. The two default AS923-1 channels are 923.2 and 923.4 MHz. Check regional duty cycle, dwell and network limits in addition to the [kit conditions](japan-giteki.md).
- [RadioLib's AS923 band](https://github.com/jgromes/RadioLib/blob/7.7.1/src/protocols/LoRaWAN/LoRaWANBands.cpp#L416-L432) spans 915–928 MHz and lists a power maximum of 16. A regional EIRP setting and a module's rated output are different quantities. Enforce the 10 dBm certificate ceiling and any tighter limits with antenna, feed and tolerance accounted for. Restrict to a reviewed network plan. Check CFList, LinkADRReq, NewChannelReq, TxParamSetupReq and restored state, then recheck the effective settings before each emission.
- Count the complete PHYPayload. At SF7/BW125, CR 4/5, preamble 8, explicit header and uplink CRC, a 23-byte Join-request takes 61,696 µs. A 20-byte application record with 13 bytes of framing and no FOpts takes 71,936 µs. These examples illustrate framing overhead only. Use the actual data rate for every frame.
- LoRa CAD by itself cannot demonstrate calibrated detection of non-LoRa energy across the required units. Recheck after a delayed launch, restore the staged packet and modulation after sensing, and bound the time to RF onset. Keep independent radio cutoff, quiet time and rolling accounting across joins, retries, MAC-only frames and resets. A millisecond-truncated airtime check cannot enforce a strict microsecond limit.
