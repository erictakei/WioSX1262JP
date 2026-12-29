// Wait for the radio, read the sensor on analog pin A0, send the value, then wait a minute.
#include <WioSX1262JP.h>
void setup() {
  Serial.begin(115200);
  LoRaJP.setNetworkId(1234);
  LoRaJP.setDeviceId(5);
  if (!LoRaJP.begin()) Serial.println("Check the radio connection and restart");
}

void loop() {
  // Check the wait for 5 bytes. A reading of 219 is sent as "00219".
  long waitMs = LoRaJP.timeUntilSendMs(5);
  if (waitMs == 0) {
    String value = String(analogRead(A0));
    while (value.length() < 5) value = "0" + value;
    LoRaJP.send(value.c_str());
  }
  if (waitMs > 0) delay(waitMs);
  else delay(60000);
}
