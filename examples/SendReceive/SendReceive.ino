// Listen for W1 frames. Request a real TX as soon as allowed, then once a minute.
// Check the marked kit, supplied LoRa antenna and docs/japan-giteki.md first.
#include <WioSX1262JP.h>

constexpr uint32_t intervalMs = 60000;  // Wait 60 s after each attempt, not before the first.
bool ready = false;
bool first = true;
uint32_t lastAttempt = 0;

void setup() {
  Serial.begin(115200);
  WioSX1262JP::Settings profile;
  profile.periodMs = intervalMs;
  // Default RAM + RTC tracking loses history at power loss. For NVS recovery
  // enable this before begin. Missing history then requires a quiet hour.
  // profile.persistAirtime = true;
  // Choose a shared Network ID (1234) and a unique Device ID (3) per board.
  const int16_t err = WioSX1262JP::Radio::begin(profile, 1234, 3);
  ready = err == 0;
  Serial.printf("Radio init %d. Automatic TX every minute when allowed.\n", int(err));
}

void loop() {
  using namespace WioSX1262JP;
  if (!ready) {
    delay(100);
    return;
  }
  Frame frame;
  const Result rx = Radio::poll(frame);
  if (rx.event == Event::received)
    Serial.printf("RX station=%08lX %u bytes\n", (unsigned long)frame.station, unsigned(frame.length));
  if (rx.event == Event::fault) {
    Serial.printf("RX fault %d\n", int(rx.error));
    ready = false;
    return;
  }
  if (first || millis() - lastAttempt >= intervalMs) {
    const TxResult tx = Radio::send("hello");
    switch (tx.state) {
      case TxState::sent: Serial.println("TxDone"); break;
      case TxState::busy: Serial.println("Channel busy"); break;
      case TxState::wait:
        // The timing guard has not admitted an attempt. Keep listening.
        delay(10);
        return;
      case TxState::budget: Serial.println("Rolling budget exhausted"); break;
      case TxState::stale: Serial.println("Sensing expired"); break;
      case TxState::rejected:
        for (unsigned i = 0; i < unsigned(Issue::count); ++i)
          if (tx.report.has(Issue(i))) Serial.println(message(Issue(i)));
        break;
      case TxState::fault:
        Serial.printf("Fault %d, possible RF %d\n", int(tx.error), int(tx.attempted));
        ready = false;
        break;
    }
    first = false;
    lastAttempt = millis();  // A busy channel also consumes this slot.
  }
  delay(1);
}
