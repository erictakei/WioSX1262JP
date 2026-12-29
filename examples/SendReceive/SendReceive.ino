// Send "hello" once a minute. Show incoming text in Serial Monitor between attempts.
#include <WioSX1262JP.h>
using WioSX1262JP::TxState;

bool first = true;
uint32_t lastAttemptMs = 0;

void setup() {
  Serial.begin(115200);
  LoRaJP.setNetworkId(1234);
  LoRaJP.setDeviceId(3);
  if (!LoRaJP.begin()) Serial.println("Check the radio connection and restart");
}

void loop() {
  delay(10);
  if (LoRaJP.receive()) Serial.println(LoRaJP.message());

  // Try once at startup. Then keep listening until a minute has passed.
  uint32_t now = millis();
  if (!first && now - lastAttemptMs < 60000) return;
  TxState result = LoRaJP.send("hello").state;
  if (result == TxState::wait) return;
  first = false;
  lastAttemptMs = now;
  if (result == TxState::sent) Serial.println("Sent");
  if (result == TxState::fault) Serial.println("Radio stopped. Check the connection and restart");
}
