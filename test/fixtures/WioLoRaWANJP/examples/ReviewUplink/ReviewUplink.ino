// Test the transitive Arduino dependency with synthetic inputs and no radio calls.
#include <WioLoRaWANJP.h>

void setup() {
  Serial.begin(115200);
  WioSX1262JP::Settings radio;
  radio.frequencyKHz = 923400;
  // Example only. Review the full constructed frame in an actual adapter.
  const auto report = WioLoRaWANJP::planUplink(radio, 33);
  Serial.printf("Estimated %lu us. Offline review only.\n", (unsigned long)report.airtimeUs);
  for (unsigned n = 0; n < unsigned(WioSX1262JP::Issue::count); ++n) {
    const auto issue = WioSX1262JP::Issue(n);
    if (report.has(issue)) Serial.println(WioSX1262JP::message(issue));
  }
}

void loop() {}
