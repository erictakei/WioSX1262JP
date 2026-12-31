> [!WARNING]
> WioSX1262JP is still under development. Please do not use it yet.

### WioSX1262JP
Arduino LoRa for Wio-SX1262 in Japan

---

**English** | [日本語](README.ja.md)

Send and receive point-to-point LoRa packets with the Seeed Studio XIAO ESP32S3 + Wio-SX1262 kit. The library checks radio settings, senses the channel before each transmission and tracks airtime over a rolling hour.

[Open the Wio-SX1262 LoRa Transmission Planner for Japan](https://erictakei.github.io/WioSX1262JP/) to check packet sizes, estimate wait times and generate an Arduino sketch.

## Minimal sender and receiver

Attach the supplied LoRa antennas to both kits and [install the library](#installation). **The sender transmits automatically.** The default TX power is 8 dBm. Check the [Giteki (技適) and operating conditions](docs/japan-giteki.md) before uploading. Start the receiver first.

Set **Network ID** to `1234` on both boards. Use a different **Device ID** for each board, `5` for the sender and `2` for the receiver.

```arduino
// Sender. Send "hello" once after startup, then once a minute.
#include <WioSX1262JP.h>
using WioSX1262JP::TxState;

void setup() {
  Serial.begin(115200);
  // Match the receiver's Network ID. Give each board its own Device ID.
  LoRaJP.setNetworkId(1234);
  LoRaJP.setDeviceId(5);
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

```arduino
// Receiver. Show each new message in Serial Monitor at 115200 baud.
#include <WioSX1262JP.h>

void setup() {
  Serial.begin(115200);
  LoRaJP.setNetworkId(1234);
  LoRaJP.setDeviceId(2);
  if (!LoRaJP.begin()) Serial.println("Check the radio connection and restart");
}

void loop() {
  if (LoRaJP.receive()) Serial.println(LoRaJP.message());
  delay(1);
}
```

Look for `hello` in Serial Monitor on the receiver at 115200 baud. On a cold start, the sender normally waits about four seconds to allow for a required pause after any previous transmission.

[PeriodicSensor](examples/PeriodicSensor/PeriodicSensor.ino) sends the reading from an analog sensor connected to input pin `A0`. It [checks the radio wait before sampling](docs/getting-started.md#sensor-events-and-mixed-traffic) to keep the reading fresh.

The default settings lose airtime history on power loss and clear saved airtime at initialization. See [how to keep airtime history across power loss](docs/getting-started.md#keep-airtime-history-across-power-loss).

## Seeed Studio hardware

<p align="center">
  <img src="images/wio-sx1262.jpg" width="45%" alt="XIAO ESP32S3 and Wio-SX1262 with both antennas connected">
  <img src="images/lora-antenna-860-930M-A-03.jpg" width="49%" alt="Close-up of the narrow LoRa antenna marked 860-930M A-03">
</p>

The narrow antenna marked `860-930M A-03` connects to the Wio-SX1262 for LoRa.

> [Seeed Studio confirmed](docs/japan-giteki.md#what-seeed-support-explained) that the LoRa antenna supplied with this kit was one of the antennas used in the Wio-SX1262’s Giteki certification tests for Japan.

| Hardware | Store | Official Wiki |
| --- | --- | --- |
| **XIAO ESP32S3 + Wio-SX1262 board-to-board (B2B) kit** supported by this library | [Buy the kit](https://www.seeedstudio.com/Wio-SX1262-with-XIAO-ESP32S3-p-5982.html) | [English](https://wiki.seeedstudio.com/wio_sx1262_with_xiao_esp32s3_kit/) · [Japanese](https://wiki.seeedstudio.com/ja/wio_sx1262_with_xiao_esp32s3_kit/) |
| Wio-SX1262 module with IPEX — reference for custom board designs | [Module only](https://www.seeedstudio.com/Wio-SX1262-Wireless-Module-p-5981.html) | [Module overview](https://wiki.seeedstudio.com/wio_sx1262/) |

Before transmitting, check the **Giteki (技適)** mark on your module against [Seeed’s certificate R 201-250230 (PDF)](https://files.seeedstudio.com/Seeed_Certificate/documents_certificate/113991436-TELEC.pdf) and review the [antenna and operating conditions](docs/japan-giteki.md). The certificate covers radio equipment. The library checks settings and cannot certify the assembled device.

## Installation

1. In Arduino IDE, install **esp32 by Espressif Systems 3.3.11** in Boards Manager and select **XIAO_ESP32S3**.
2. Install **RadioLib 7.7.1** in Library Manager. WioSX1262JP checks both versions at compile time.
3. [Download WioSX1262JP as a ZIP](https://github.com/erictakei/WioSX1262JP/archive/refs/heads/main.zip). Keep the archive intact.
4. In Arduino IDE, choose **Sketch → Include Library → Add .ZIP Library…** and select the downloaded ZIP.

Open **File → Examples → WioSX1262JP**. [Choose a sketch by what you want to try](docs/getting-started.md#choose-an-example).

## Learn more

[Send and receive your first packet](docs/getting-started.md) covers choosing IDs for two boards, combining periodic and event-driven messages, and changing channels.

[Payload limits and wait times](docs/getting-started.md#how-much-data-fits) · [Seeed’s guidance](docs/japan-giteki.md#what-seeed-support-explained) · [API reference](docs/api.md)

## License

WioSX1262JP is available under the [MIT License](LICENSE). External dependencies and linked documents retain their own licenses. The license grants no radio certification or endorsement by Seeed Studio.
