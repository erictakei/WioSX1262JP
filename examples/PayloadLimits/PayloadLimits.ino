// Compare the configured and current W1 limits in Serial Monitor without sending.
#include <WioSX1262JP.h>

bool ready = false;

void setup() {
  Serial.begin(115200);
  // Preserve any saved usage from a previous sketch. With no saved history,
  // the current limit can stay zero for an hour. The configured limit is immediate.
  LoRaJP.setAirtimePersistence(true);
  // Optional for a sender. Wait at least 10 times the charged duration after TX.
  // LoRaJP.setTenfoldPause(true);
  ready = LoRaJP.begin();
  if (!ready) Serial.println("Radio initialization failed");
}

void loop() {
  if (!ready) { delay(100); return; }

  // Both counts exclude the 5 bytes added by W1. Keep errors signed.
  const int32_t configured = LoRaJP.maxPayloadBytes();
  const int32_t now = WioSX1262JP::Radio::maxPayloadBytesNow();
  if (configured < 0 || now < 0) {
    Serial.print("Query error = ");
    Serial.println(configured < 0 ? configured : now);
    ready = false;
    return;
  }

  Serial.print("Configured bytes = ");
  Serial.println(configured);
  Serial.print("Bytes with no known wait = ");
  Serial.println(now);
  const int32_t recordBytes = 8;
  if (now < recordBytes) {
    // A negative timing result is an error. Zero means try again now.
    Serial.print("Recheck one record in ms (negative = error) = ");
    Serial.println(LoRaJP.timeUntilSendMs(recordBytes));
  }
  // Keep complete records. A zero during startup means wait and check again.
  // Only send() can sense the channel and try a real transmission.
  Serial.print("Whole 8-byte records that fit now = ");
  Serial.println(now / recordBytes);
  delay(1000);  // Refresh the display once a second.
}
