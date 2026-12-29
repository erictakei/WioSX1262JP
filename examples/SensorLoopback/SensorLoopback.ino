// Every 30 seconds, pack two readings into six bytes and print the decoded values. No radio.
#include <WioSX1262JP.h>
WioSX1262JP::Bench bench;

void setup() {
  Serial.begin(115200);
  bench.begin();
}

void loop() {
  delay(30000);
  // Version 1, sensor 7, then 23.5 degrees C and 3810 mV, low byte first.
  uint8_t data[] = {1, 7, lowByte(235), highByte(235), lowByte(3810), highByte(3810)};
  WioSX1262JP::Frame copy;
  if (bench.simulate(data, sizeof(data), copy) != WioSX1262JP::Simulation::simulated) return;
  if (copy.length != 6 || copy.bytes[0] != 1) return;
  float degrees = word(copy.bytes[3], copy.bytes[2]) / 10.0;
  int millivolts = word(copy.bytes[5], copy.bytes[4]);
  Serial.printf("Sensor %d: %.1f C, %d mV\n", copy.bytes[1], degrees, millivolts);
}
