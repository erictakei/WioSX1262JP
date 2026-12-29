// Estimate airtime for one example LoRaWAN packet. This test never uses the radio.
// Open Serial Monitor at 115200 baud and restart the board to see the checks.
#include <WioLoRaWANJP.h>

void setup() {
  Serial.begin(115200);
  WioSX1262JP::Settings radio;
  radio.frequencyKHz = 923400;
  // Count the complete packet, including the network headers and integrity check.
  const size_t packetBytes = 33;
  const WioSX1262JP::Report report = WioLoRaWANJP::planUplink(radio, packetBytes);
  Serial.printf("Estimated airtime: %lu microseconds.\n", (unsigned long)report.airtimeUs);
  for (unsigned n = 0; n < unsigned(WioSX1262JP::Issue::count); ++n) {
    const auto issue = WioSX1262JP::Issue(n);
    if (report.has(issue)) Serial.println(WioSX1262JP::message(issue));
  }
}

void loop() {}
