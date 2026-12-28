// Select the same channel on both kits using Serial Monitor. Listen only.
#include <WioSX1262JP.h>

bool listening = false;

void printChannel() {
  Serial.print("CH");
  Serial.print(LoRaJP.getChannel());
  Serial.print(" at ");
  Serial.print(LoRaJP.getFrequencyKHz());
  Serial.println(" kHz");
}

void setup() {
  Serial.begin(115200);
  // Choose a starting channel before begin(). No radio access until begin().
  listening = LoRaJP.setChannel(37) && LoRaJP.begin();
  if (!listening) {
    Serial.println("Radio init failed");
    return;
  }
  printChannel();
  Serial.println("Type 1 for CH37 or 2 for CH38. Change the other peer too.");
}

void loop() {
  if (!listening) return;
  if (LoRaJP.receive()) Serial.println(LoRaJP.message());
  const int key = Serial.read();
  if (key != '1' && key != '2') return;

  // This retunes only this radio. It sends no command to the other kit.
  if (!LoRaJP.setChannel(key == '1' ? 37 : 38)) {
    Serial.println("Channel change failed");
    if (LoRaJP.getFrequencyKHz() < 0) listening = false;
    return;
  }
  printChannel();
}
