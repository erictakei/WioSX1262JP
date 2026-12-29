// See how many 8-byte readings fit in a message. No packets are sent.
#include <WioSX1262JP.h>
void setup() {
  Serial.begin(115200);
  // Keep saved airtime. Without a record the first wait can be an hour.
  LoRaJP.setAirtimePersistence(true);
  if (!LoRaJP.begin()) Serial.println("Check the radio connection and restart");
}

void loop() {
  delay(1000);
  int maximum = LoRaJP.maxPayloadBytes();
  int available = WioSX1262JP::Radio::maxPayloadBytesNow();
  if (maximum < 0 || available < 0) {
    Serial.println("Radio unavailable");
  } else {
    Serial.printf("Maximum: %d bytes. Available now: %d bytes.\n", maximum, available);
    Serial.printf("Whole readings that fit now: %d\n", available / 8);
  }
}
