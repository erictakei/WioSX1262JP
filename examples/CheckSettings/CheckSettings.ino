// Compare two hypothetical settings locally. No SPI or transmitter is used.
#include <WioSX1262JP.h>

void printReport(int powerDbm) {
  using namespace WioSX1262JP;
  Settings s;
  s.payloadBytes = 20;
  s.periodMs = 30000;
  s.powerDbm = powerDbm;
  const Report report = check(s);
  Serial.printf("\n%d dBm, %lu us. Offline check.\n", powerDbm, (unsigned long)report.airtimeUs);
  for (unsigned i = 0; i < unsigned(Issue::count); ++i) {
    const auto issue = Issue(i);
    if (!report.has(issue)) continue;
    const char *kind = level(issue) == Level::error ? "ERROR" :
                       level(issue) == Level::unsupported ? "UNSUPPORTED" : "VERIFY";
    Serial.printf("%s [%s] %s\n", kind, code(issue), message(issue));
  }
}

void setup() {
  Serial.begin(115200);
}

void loop() {
  printReport(WioSX1262JP::Settings{}.powerDbm);  // Compare the library default with an invalid request.
  printReport(14);  // Intentional error, for diagnosis only.
  delay(5000);
}
