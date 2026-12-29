// Compare 8 and 14 dBm in Serial Monitor without transmitting. Expect a power error at 14.
#include <WioSX1262JP.h>
using namespace WioSX1262JP;

void setup() {
  Serial.begin(115200);
}

void checkPower(int power) {
  Settings settings;
  settings.powerDbm = power;
  settings.payloadBytes = 20;
  settings.periodMs = 30000;
  Report report = check(settings);
  Serial.printf("\n%d dBm\n", power);
  for (int i = 0; i < int(Issue::count); i++) {
    Issue issue = Issue(i);
    if (!report.has(issue)) continue;
    if (level(issue) == Level::error) Serial.print("ERROR ");
    Serial.printf("[%s] %s\n", code(issue), message(issue));
  }
}

void loop() {
  checkPower(8);
  checkPower(14);
  delay(5000);
}
