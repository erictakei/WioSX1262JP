// Encode a synthetic temperature and supply reading, then decode a local copy.
// Wire format: version, sensor ID, tenths of a degree C and mV (little endian).
#include <WioSX1262JP.h>

WioSX1262JP::Bench sensor;
constexpr uint32_t intervalMs = 30000;
uint32_t lastMs;

void setup() {
  Serial.begin(115200);
  lastMs = millis();
  sensor.begin();
}

void loop() {
  const uint32_t now = millis();
  if (now - lastMs < intervalMs) {
    delay(10);
    return;
  }
  lastMs = now;
  const uint16_t tenths = 235;
  const uint16_t millivolts = 3810;
  const uint8_t data[] = {1, 7, uint8_t(tenths), uint8_t(tenths >> 8),
                          uint8_t(millivolts), uint8_t(millivolts >> 8)};
  WioSX1262JP::Settings settings;
  settings.payloadBytes = sizeof(data);
  settings.periodMs = intervalMs;
  const auto report = WioSX1262JP::check(settings);
  if (report.has(WioSX1262JP::Level::error) || report.has(WioSX1262JP::Level::unsupported)) {
    Serial.println("Check settings before simulating.");
    return;
  }

  WioSX1262JP::Frame local;
  if (sensor.simulate(data, sizeof(data), local) != WioSX1262JP::Simulation::simulated) return;
  if (local.length != sizeof(data) || local.bytes[0] != 1) return;
  const uint8_t *p = local.bytes;
  const uint16_t temp = p[2] | (uint16_t(p[3]) << 8);
  const uint16_t mv = p[4] | (uint16_t(p[5]) << 8);
  Serial.printf("Local only. ID %u, %.1f C, %u mV, estimated %lu us\n",
                unsigned(p[1]), temp / 10.0f, unsigned(mv), (unsigned long)report.airtimeUs);
}
