// Run a local synthetic frame once per 30 seconds. No radio hardware is accessed.
#include <WioSX1262JP.h>

WioSX1262JP::Bench bench;
uint32_t previous;
constexpr uint32_t cycleMs = 30000;

void setup() {
  Serial.begin(115200);
  bench.begin();
  previous = millis();
  Serial.println("Offline bench. First frame in 30 seconds.");
}

void loop() {
  const uint32_t now = millis();
  if (now - previous >= cycleMs) {
    previous = now;
    const char sample[] = "Hello from XIAO";
    WioSX1262JP::Frame copy;
    const auto result = bench.simulate(sample, copy);
    if (result == WioSX1262JP::Simulation::simulated)
      Serial.printf("Simulated %u bytes, %lu us in RAM. No RF.\n",
                    unsigned(copy.length), (unsigned long)WioSX1262JP::timeOnAirUs(copy.length));
    else
      Serial.println("Simulation skipped.");
  }
  delay(10);
}
