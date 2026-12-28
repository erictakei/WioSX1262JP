// Generate a finite Arduino replay from validated numbers only. Never embed user text.
// Keep one cursor per input line so a long periodic trace stays small on the device.
"use strict";
function trafficSketch(plan) {
  const sizes = plan.rules.map((r, i) =>
    "const uint8_t sizes" + i + "[] = {" + r.sizes.join(", ") + "};");
  const streams = plan.rules.map((r, i) =>
    "  {" + r.start + "ULL, " + r.gap + "ULL, " + r.count + ", sizes" + i +
    ", sizeof(sizes" + i + "), 0},");
  const settings = Object.entries(plan.link).map(([k, v]) => "  settings." + k + " = " + v + ";");
  return `// TrafficPlan.ino | WioSX1262JP on XIAO ESP32S3 with Wio-SX1262 B2B.
// Real TX when flashed. Verify the kit, antenna, sensing and RF conditions first.
// Each boot replays this finite example once. Only Radio::send can admit a packet.
#include <WioSX1262JP.h>
#include <esp_timer.h>
using namespace WioSX1262JP;

${sizes.join("\n")}
struct TrafficRule {
  uint64_t nextMs, spacingMs;
  uint32_t remaining;
  const uint8_t *sizes;
  size_t count, cursor;
};

// Start and spacing are milliseconds from the first eligible instant.
// Equal timestamps keep input line order. A zero spacing groups a batch.
TrafficRule streams[] = {
${streams.join("\n")}
};
uint8_t payload[${plan.largest}] = {};  // Synthetic application data. W1 adds ${plan.headerBytes} bytes.
bool running = false;
bool started = false;
uint64_t originUs = 0, checkAgainUs = 0;

void setup() {
  Serial.begin(115200);
  Settings settings;
${settings.join("\n")}
  settings.periodMs = 0;  // This sketch schedules the requests, including events.
  settings.persistAirtime = true;  // Protect restart history. Missing history can cost an hour.
  int16_t error = Radio::begin(settings);
  if (error) Serial.printf("Radio initialization failed (%d)\\n", error);
  running = error == 0;
}

void loop() {
  if (!running) { delay(100); return; }
  delay(1);
  uint64_t nowUs = esp_timer_get_time();
  if (nowUs < checkAgainUs) return;
  TrafficRule *item = nullptr;
  for (TrafficRule &s : streams) {
    if (s.remaining && (!item || s.nextMs < item->nextMs)) item = &s;
  }
  if (!item) {
    Serial.println("Replay finished");
    running = false;
    return;
  }
  if (started && (nowUs - originUs) / 1000 < item->nextMs) return;

  size_t bytes = item->sizes[item->cursor];
  // Positive means milliseconds to recheck. Zero only means we can try.
  int32_t waitMs = Radio::timeUntilSendMs(bytes);
  if (waitMs < 0) {
    Serial.printf("Timing error (%ld)\\n", (long)waitMs);
    running = false;
    return;
  }
  if (waitMs > 0) {
    Serial.printf("Recheck in %ld ms\\n", (long)waitMs);
    checkAgainUs = nowUs + uint64_t(waitMs) * 1000;
    return;
  }
  if (!started) {
    originUs = nowUs;
    started = true;
    if (item->nextMs) return;
  }

  // Replace the zeros with exactly 'bytes' of serialized sensor data here.
  TxResult result = Radio::send(payload, bytes);
  if (result.state != TxState::sent) {
    // Stop even on busy or stale. An attempted TX may already have emitted.
    Serial.printf("Stopped. State %u, error %d, attempted %d\\n",
                  unsigned(result.state), result.error, result.attempted);
    running = false;
    return;
  }
  Serial.printf("Tried at %llu ms, sent %u bytes locally\\n",
                (unsigned long long)((nowUs - originUs) / 1000), unsigned(bytes));
  --item->remaining;
  item->nextMs += item->spacingMs;
  item->cursor = (item->cursor + 1) % item->count;
}
`;
}
if (typeof module !== "undefined") module.exports = {trafficSketch};
