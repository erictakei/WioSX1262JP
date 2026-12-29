// Compare Arduino reporting patterns on the real send path with simulated time.
// Each scenario gets a fresh process. The sketch clock excludes mock SPI latency.
#include <WioSX1262JP.h>
#include <RadioLib.h>
#include <cassert>
#include <cstring>
#include <string>

using namespace WioSX1262JP;
constexpr uint32_t minuteMs = 60 * 1000;
constexpr uint32_t loopMs = 10;
constexpr uint32_t guardMs = detail::coldGuardUs / 1000;

static void advance(uint32_t ms) {
  fake::now += ms;
  fake::us += int64_t(ms) * 1000;
}

static void expectPayload(const char *text) {
  assert(fake::wireSize == headerSize + strlen(text));
  assert(!memcmp(fake::wire + headerSize, text, strlen(text)));
}

namespace sensor {
// Arduino String operations used by PeriodicSensor, backed by the host string.
struct String : std::string {
  using std::string::operator=;
  explicit String(uint16_t n) : std::string(std::to_string(n)) {}
};
constexpr int A0 = 1;
unsigned reads = 0;
uint16_t value = 0;
uint16_t analogRead(int pin) {
  assert(pin == A0);
  ++reads;
  return value;
}
struct {
  int warnings = 0;
  void begin(int) {}
  void println(const char *line) {
    if (strstr(line, "Check the radio connection")) ++warnings;
  }
} Serial;
#include "../examples/PeriodicSensor/PeriodicSensor.ino"
}

static void failedSensorInit() {
  fake::fail = 1;  // The radio driver rejects begin().
  sensor::setup();
  assert(LoRaJP.timeUntilSendMs(5) == detail::unavailable);
  fake::fail = 0;
  const auto attempts = fake::inits;
  const auto start = fake::us;
  sensor::loop();
  sensor::loop();
  // An error never triggers a sensor read, a negative delay or a radio restart.
  assert(fake::us == start + 2 * minuteMs * 1000 && fake::inits == attempts);
  assert(sensor::Serial.warnings == 1);
  assert(!sensor::reads && !fake::writes && !fake::samples);
}

static void periodic() {
  // Run the actual sketch. The fake delay advances the radio clock immediately.
  sensor::setup();
  const int64_t start = fake::us;
  advance(1000);
  assert(LoRaJP.timeUntilSendMs(5) == int32_t(guardMs - 1000));
  sensor::loop();
  assert(fake::us == start + detail::coldGuardUs);
  assert(LoRaJP.timeUntilSendMs(5) == 0);
  assert(!sensor::reads && !fake::writes && !fake::samples);

  // The first reading follows only the startup wait. Later attempts each
  // include the full sketch delay, even when the channel was occupied.
  constexpr int64_t intervalUs = int64_t(minuteMs) * 1000;
  sensor::value = 219;
  const int64_t first = fake::us;
  sensor::loop();
  assert(sensor::reads == 1 && fake::writes == 1);
  assert(fake::us >= first + intervalUs);
  expectPayload("00219");
  const int64_t busy = fake::us;
  fake::rssi = 160;
  assert(LoRaJP.timeUntilSendMs(5) == 0);  // Only send() checks the channel.
  sensor::loop();
  assert(sensor::reads == 2 && fake::writes == 1);
  assert(fake::us >= busy + intervalUs);
  fake::rssi = 200;
  sensor::value = 3012;
  sensor::loop();
  assert(sensor::reads == 3 && fake::writes == 2);
  expectPayload("03012");

  // A possible TX followed by a fault must never trigger another reading.
  fake::fail = RADIOLIB_SX126X_CMD_SET_TX;
  sensor::loop();
  assert(sensor::reads == 4 && fake::writes == 3);
  const int64_t fault = fake::us;
  sensor::loop();
  assert(fake::us == fault + intervalUs && sensor::reads == 4 && fake::writes == 3);
}

static const char *readSensorText() {
  return millis() < guardMs ? "T=18" : "T=19";
}

static void oncePerTick() {
  // An eager first tick with no pending request misses the startup window.
  auto report = [] { return LoRaJP.send(readSensorText()).state; };
  assert(report() == TxState::wait);
  advance(guardMs);
  assert(fake::writes == 0);
  advance(minuteMs - guardMs);
  assert(report() == TxState::sent && fake::writes == 1);
  expectPayload("T=19");
}

// The timer and sensor both run in loop(). No message is stored while waiting.
static bool pending = false;
static uint32_t finishedAt = 0;
static void requestReport() { pending = true; }

static TxResult onReading(const char *text) {
  assert(pending);
  const auto tx = LoRaJP.send(text);
  pending = tx.state == TxState::wait;
  if (!pending) finishedAt = millis();
  return tx;
}

static void weather() {
  constexpr uint32_t sampleMs = 1000, conversionMs = 150;
  requestReport();  // Explicit first request. Each later one follows completion.
  unsigned conversions = 0;
  uint32_t began = 0;
  for (uint32_t start = 0; start <= guardMs + minuteMs + conversionMs; start += loopMs) {
    assert(millis() == start);
    assert(!LoRaJP.receive());  // RX still gets polled during conversion.
    if (!pending && uint32_t(millis() - finishedAt) >= minuteMs) requestReport();

    // A synthetic probe starts a conversion on request, then at most once per
    // second while waiting. No blocking sensor read in the radio transaction.
    if (pending && (!conversions || uint32_t(start - began) >= sampleMs)) {
      ++conversions;
      began = start;
    }
    if (pending && start - began == conversionMs) {
      const auto state = onReading(began < guardMs ? "T=18" : "T=19").state;
      if (began < guardMs) assert(state == TxState::wait && !fake::samples);
      else assert(state == TxState::sent);
    }
    advance(loopMs);
  }
  // First report used a fresh reading. The second conversion has just started.
  assert(fake::writes == 1 && finishedAt == guardMs + conversionMs);
  assert(pending && conversions == 6);
  expectPayload("T=19");
  advance(conversionMs - loopMs);
  assert(onReading("T=20").state == TxState::sent && fake::writes == 2 && !pending);
  expectPayload("T=20");
}

static void blocked() {
  advance(guardMs);
  requestReport();
  fake::rssi = 160;  // Busy carrier sense ends this weather report.
  const auto busy = onReading("T=21");
  assert(busy.state == TxState::busy && !busy.attempted && !pending && !fake::writes);
  advance(minuteMs);
  requestReport();
  fake::rssi = 200;
  fake::fail = RADIOLIB_SX126X_CMD_SET_TX;
  const auto fault = onReading("T=22");
  assert(fault.state == TxState::fault && fault.attempted && !pending);
  assert(fake::writes == 1);
}

static void door() {
  // The contact opens then closes during startup. Freeze the original event.
  advance(1000);
  char contact[] = "open #7 at 1000";
  char event[sizeof contact];
  memcpy(event, contact, sizeof event);
  assert(LoRaJP.send(event).state == TxState::wait);
  advance(2000);
  strcpy(contact, "closed");
  advance(guardMs - millis());
  assert(strcmp(contact, event) && LoRaJP.send(event).state == TxState::sent);
  assert(fake::writes == 1);
  expectPayload("open #7 at 1000");
}

int main(int argc, char **argv) {
  fake::expected.periodMs = 0;
  assert(argc == 2);
  if (!strcmp(argv[1], "init-failure")) {
    failedSensorInit();
    return 0;
  }
  if (!strcmp(argv[1], "periodic")) {
    periodic();
    return 0;
  }
  assert(LoRaJP.begin());
  if (!strcmp(argv[1], "tick")) oncePerTick();
  else if (!strcmp(argv[1], "weather")) weather();
  else if (!strcmp(argv[1], "door")) door();
  else if (!strcmp(argv[1], "blocked")) blocked();
  else assert(false);
}
