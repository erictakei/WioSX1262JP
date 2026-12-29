// Send "status" every minute. Type ! in Serial Monitor to give "alarm" priority.
#include <WioSX1262JP.h>
using WioSX1262JP::TxState;

bool alertPending = false;
bool firstStatus = true;
uint32_t lastStatusMs = 0;

void setup() {
  Serial.begin(115200);
  LoRaJP.setNetworkId(1234);
  LoRaJP.setDeviceId(4);
  if (!LoRaJP.begin()) Serial.println("Check the radio connection and restart");
}

void loop() {
  delay(10);
  if (Serial.available() && Serial.read() == '!') alertPending = true;
  if (alertPending) {
    if (LoRaJP.send("alarm").state != TxState::wait) alertPending = false;
    return;
  }

  // An alarm never resets the one-minute timer.
  if (!firstStatus && millis() - lastStatusMs < 60000) return;
  if (LoRaJP.send("status").state == TxState::wait) return;
  firstStatus = false;
  lastStatusMs = millis();
}
