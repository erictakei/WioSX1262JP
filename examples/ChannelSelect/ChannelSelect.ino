// Listen for text. Type 1 or 2 in Serial Monitor to switch to channel 37 or 38.
#include <WioSX1262JP.h>
bool listening;

void setup() {
  Serial.begin(115200);
  listening = LoRaJP.begin();
  if (!listening) Serial.println("Check the radio connection and restart");
}

void loop() {
  delay(1);
  if (!listening) return;
  if (LoRaJP.receive()) Serial.println(LoRaJP.message());
  int key = Serial.read();
  if (key == '1') listening = LoRaJP.setChannel(37);
  else if (key == '2') listening = LoRaJP.setChannel(38);
  else return;
  if (listening) Serial.printf("Listening on CH%d at %d kHz\n", LoRaJP.getChannel(), LoRaJP.getFrequencyKHz());
  else Serial.println("Channel change failed. Restart the board.");
}
