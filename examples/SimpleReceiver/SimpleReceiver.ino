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
