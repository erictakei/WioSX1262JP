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
