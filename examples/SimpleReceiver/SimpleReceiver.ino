// Print the sender ID and received text without sending a reply.
#include <WioSX1262JP.h>

void setup() {
  Serial.begin(115200);
  // Choose one Network ID for your project. Use it on both boards.
  LoRaJP.setNetworkId(1234);
  // Choose a different Device ID for each board in that project.
  LoRaJP.setDeviceId(2);

  if (!LoRaJP.begin()) Serial.println("Radio init failed");
}

void loop() {
  // Check for a new text message from this network. No reply is sent.
  if (LoRaJP.receive()) {
    // Print the sender's Network ID and Device ID as one hexadecimal number.
    Serial.print(LoRaJP.senderId(), HEX);
    Serial.print("  ");
    Serial.println(LoRaJP.message());
  }
  delay(1);
}
