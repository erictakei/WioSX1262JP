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
// This sketch transmits automatically. Check the kit, antenna and operating conditions first.
// Open Serial Monitor at 115200 baud. The plan runs once per boot, after any startup wait.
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

// Each row lists the start (ms), spacing (ms), number of messages, byte sizes,
// number of sizes and starting index. Zero spacing means a batch.
TrafficRule streams[] = {
${streams.join("\n")}
};
// Test data filled with zeros. The library adds ${plan.headerBytes} header bytes.
uint8_t payload[${plan.largest}] = {};
bool running = false;
bool started = false;
uint64_t originUs = 0, checkAgainUs = 0;

void setup() {
  Serial.begin(115200);
  Settings settings;
${settings.join("\n")}
  // Use the times above, including one-off events.
  settings.periodMs = 0;
  // Save usage across restarts. Without history the first wait can be an hour.
  settings.persistAirtime = true;
  int16_t error = Radio::begin(settings);
  if (error) Serial.printf("Radio initialization failed (%d)\\n", error);
  running = error == 0;
}

void loop() {
  if (!running) { delay(100); return; }
  delay(1);
  uint64_t nowUs = esp_timer_get_time();
  if (nowUs < checkAgainUs) return;
  // Choose the earliest remaining message. For a tie, use the first row.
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
  // Startup, a recent transmission or the hourly limit can delay this message.
  // The result is milliseconds to wait, zero to try now, or a negative error code.
  int32_t waitMs = Radio::timeUntilSendMs(bytes);
  if (waitMs < 0) {
    Serial.printf("Timing error (%ld)\\n", (long)waitMs);
    running = false;
    return;
  }
  if (waitMs > 0) {
    Serial.printf("Waiting %ld ms before checking again\\n", (long)waitMs);
    checkAgainUs = nowUs + uint64_t(waitMs) * 1000;
    return;
  }
  // Start the plan clock only after the radio finishes its initial wait.
  if (!started) {
    originUs = nowUs;
    started = true;
    if (item->nextMs) return;
  }

  // For a live sensor, read it here and write exactly the planned byte count into payload.
  TxResult result = Radio::send(payload, bytes);
  if (result.state != TxState::sent) {
    // Stop without retrying. A fault can happen even after the packet leaves the radio.
    switch (result.state) {
      case TxState::busy: Serial.println("Stopped. Channel busy."); break;
      case TxState::budget: Serial.println("Stopped. Hourly airtime limit."); break;
      case TxState::stale: Serial.println("Stopped. Channel check expired."); break;
      case TxState::wait: Serial.println("Stopped. Another pause is required."); break;
      case TxState::rejected: Serial.println("Stopped. Check settings and packet size."); break;
      default: Serial.printf("Stopped. Radio error %d\\n", result.error);
    }
    if (result.attempted) Serial.println("This message may already have gone out. Check the receiver.");
    running = false;
    return;
  }
  Serial.printf("Tried at %llu ms, sent %u bytes locally\\n",
                (unsigned long long)((nowUs - originUs) / 1000), unsigned(bytes));
  --item->remaining;
  // Keep each periodic stream on its original clock, even after an event.
  item->nextMs += item->spacingMs;
  item->cursor = (item->cursor + 1) % item->count;
}
`;
}
if (typeof module !== "undefined") module.exports = {trafficSketch};
