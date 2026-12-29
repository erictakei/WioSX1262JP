// Every 30 seconds, print the estimated airtime of a text message without using the radio.
#include <WioSX1262JP.h>

WioSX1262JP::Bench bench;

void setup() {
  Serial.begin(115200);
  bench.begin();
}

void loop() {
  // The simulator expects one message every 30 seconds.
  delay(30000);
  WioSX1262JP::Frame copy;
  if (bench.simulate("Hello from XIAO", copy) == WioSX1262JP::Simulation::simulated) {
    Serial.print("Estimated airtime in microseconds: ");
    Serial.println(WioSX1262JP::timeOnAirUs(copy.length));
  }
}
