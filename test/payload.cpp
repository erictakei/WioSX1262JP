// Compare the public size queries with every candidate and actual fake sends.
#include <WioSX1262JP.h>
#include <RadioLib.h>
#include <detail/History.h>
#include <cassert>
#include <cstring>
#include <initializer_list>
using namespace WioSX1262JP;

// Independent oracle for both fixed and variable lengths. A candidate with
// zero wait may still lose carrier sense. No query should touch flash or RF.
static void limits(int configured, int live) {
  const auto time = fake::us;
  const int commits = fake::commits, samples = fake::samples, starts = fake::starts;
  const unsigned writes = fake::writes;
  int max = 0, now = 0;
  for (int n = 1; n <= int(maxFrameSize); ++n) {
    const Report plan = checkPacket(fake::expected, n);
    const bool valid = !plan.has(Level::error) && !plan.has(Level::unsupported);
    const int32_t wait = Radio::timeUntilSendMs(n);
    assert(valid == (wait >= 0));
    if (valid) max = n;
    if (!wait) now = n;
  }
  assert(max == configured && now == live);
  assert(Radio::maxPayloadBytes() == configured);
  assert(Radio::maxPayloadBytesNow() == live);
  assert(time == fake::us && commits == fake::commits && starts == fake::starts);
  assert(samples == fake::samples && writes == fake::writes);
}

static void pauses() {
  assert(LoRaJP.maxPayloadBytes() == detail::unavailable);
  assert(Radio::maxPayloadBytesNow() == detail::unavailable);
  fake::expected.periodMs = 0;
  assert(LoRaJP.begin() && LoRaJP.maxPayloadBytes() == 245);
  limits(245, 0);
  fake::us = detail::coldGuardUs;
  limits(245, 245);
  const char text[] = "01234567890123456789";
  const auto first = LoRaJP.send(text);
  assert(first.state == TxState::sent && first.report.minPauseUs == 50000);
  assert(first.report.requiredPauseUs == first.report.minPauseUs);
  fake::us += first.report.minPauseUs;
  LoRaJP.setTenfoldPause(true);
  fake::expected.tenfoldPause = true;
  assert(LoRaJP.begin());
  fake::duringTx = [] {
    assert(Radio::maxPayloadBytes() == detail::inUse);
    assert(Radio::maxPayloadBytesNow() == detail::inUse);
  };
  const auto tx = LoRaJP.send(text);
  assert(tx.state == TxState::sent && tx.report.reservedUs == 68704);
  assert(tx.report.requiredPauseUs == 50000 && tx.report.minPauseUs == 687040);
  assert(tx.airtime.remainingUs == detail::seeed::budgetUs - first.report.reservedUs);
  assert(LoRaJP.timeUntilSendMs(1) == 688);
  assert(LoRaJP.setChannel(38));
  assert(LoRaJP.maxPayloadBytes() == 245);
  limits(245, 0);
  // Reinitialization cannot cancel an outstanding optional pause.
  LoRaJP.setTenfoldPause(false);
  fake::expected.tenfoldPause = false;
  fake::expected.frequencyKHz = 923400;
  assert(LoRaJP.begin());
  fake::us += tx.report.minPauseUs - 1;
  assert(LoRaJP.send("a").state == TxState::wait);
  assert(LoRaJP.timeUntilSendMs(1) == 1);
  limits(245, 0);
  ++fake::us;
  limits(245, 245);
  assert(LoRaJP.send("a").report.minPauseUs == 50000);
}

static void budget() {
  auto &s = fake::expected;
  s.periodMs = 0;
  assert(Radio::begin(s) == 0);
  fake::us = detail::hourUs;
  uint8_t log[64] = {};
  const auto packet = checkPacket(s, sizeof log);
  const uint32_t count = detail::seeed::budgetUs / packet.reservedUs;
  for (uint32_t i = 0; i < count; ++i) {
    assert(Radio::send(log, sizeof log).state == TxState::sent);
    fake::us += packet.minPauseUs;
  }
  const auto denied = Radio::send(log, 11);
  assert(denied.state == TxState::budget && denied.airtime.remainingUs == 57174);
  limits(245, 10);
  // Fixed-length mode cannot offer a shorter packet to use the remainder.
  s.payloadBytes = 25;
  assert(Radio::begin(s) == 0);
  limits(20, 0);
  assert(Radio::timeUntilSendMs(19) == detail::badSettings);
  s.payloadBytes = 0;
  assert(Radio::begin(s) == 0);
  fake::rssi = 160;
  assert(Radio::send(log, 8).state == TxState::busy);
  limits(245, 10);
  fake::rssi = 200;
  assert(Radio::send(log, 8).state == TxState::sent);
  fake::us += packet.minPauseUs;
  limits(245, 0);
  fake::us += detail::hourUs + detail::minuteUs;
  limits(245, 245);
}

static void profiles() {
  auto &s = fake::expected;
  s.periodMs = 1000;
  assert(Radio::begin(s) == 0);
  fake::us = detail::coldGuardUs;
  limits(42, 42);
  s.tenfoldPause = true;
  assert(Radio::begin(s) == 0);
  limits(35, 35);
  s.payloadBytes = 25;
  assert(Radio::begin(s) == 0);
  limits(20, 20);
  assert(Radio::send("01234567890123456789").state == TxState::sent);
  --fake::us;
  assert(Radio::maxPayloadBytesNow() == -30006);
  fake::us += 687041;
  limits(20, 0);  // The radio period is still running.
  fake::us += 1000000;
  limits(20, 20);

  s.periodMs = 0;
  s.payloadBytes = 0;
  s.senseUs = 1000;
  for (bool tenfold : {false, true}) {
    s.tenfoldPause = tenfold;
    assert(Radio::begin(s) == 0);
    uint8_t data[150] = {};
    const auto tx = Radio::send(data, sizeof data);
    assert(tx.state == TxState::sent && tx.report.reservedUs > 200000);
    assert(tx.report.requiredPauseUs == 10 * tx.report.reservedUs);
    assert(tx.report.minPauseUs == tx.report.requiredPauseUs);
    fake::us += tx.report.minPauseUs - 1;
    limits(245, 0);
    ++fake::us;
    limits(245, 245);
  }
  s.senseUs = 6000;
  s.bandwidthKHz = 250;
  s.frequencyKHz = 923300;
  s.senseWidthKHz = 400;
  assert(Radio::begin(s) == 0);
  limits(250, 250);
  s.payloadBytes = 5;
  assert(Radio::begin(s) == detail::badSettings);
  assert(Radio::maxPayloadBytes() == detail::badSettings);
  assert(Radio::maxPayloadBytesNow() == detail::badSettings);
}

static void recovery() {
  LoRaJP.setAirtimePersistence(true);
  fake::expected.periodMs = 0;
  assert(LoRaJP.begin());
  fake::us = detail::hourUs - 1;
  limits(245, 0);
  ++fake::us;
  limits(245, 245);
  assert(fake::reservations == 0);
  fake::fail = 10;
  assert(LoRaJP.send("alarm").state == TxState::fault);
  assert(LoRaJP.maxPayloadBytes() < 0);
  assert(Radio::maxPayloadBytesNow() == -77);
}

static void uncertain() {
  auto &s = fake::expected;
  s.periodMs = 0;
  s.tenfoldPause = true;
  assert(Radio::begin(s) == 0);
  fake::us = detail::hourUs;
  fake::fail = RADIOLIB_SX126X_CMD_SET_TX;
  const auto tx = Radio::send("alarm");
  assert(tx.attempted && tx.state == TxState::fault);
  assert(tx.report.minPauseUs == 10 * tx.report.reservedUs);
  fake::fail = 0;
  s.tenfoldPause = false;
  assert(Radio::begin(s) == 0);
  // A failed SPI write might have launched. Include the latest possible end.
  fake::us += tx.report.reservedUs + tx.report.minPauseUs - 1;
  limits(245, 0);
  ++fake::us;
  limits(245, 245);
}

static void wake() {
  Settings s;
  s.periodMs = 0;
  s.tenfoldPause = true;
  const auto tx = checkPacket(s, 20);
  detail::History prior;
  assert(prior.loadStation(0) && prior.begin());
  assert(prior.finish(detail::hourUs, detail::hourUs + tx.reservedUs,
                      tx.reservedUs, tx.minPauseUs, 0, true));
  fake::resetReason = ESP_RST_DEEPSLEEP;
  constexpr uint32_t credit = 100000;
  fake::ticksRtc += credit / detail::rtcUsPerTick + 1;
  detail::History restored;
  assert(restored.loadStation(0) && restored.begin());
  const auto remaining = tx.minPauseUs - credit;
  assert(restored.availableNowUs(remaining - 1) == 0);
  assert(restored.availableNowUs(remaining) == int32_t(detail::seeed::budgetUs - tx.reservedUs));
}

// Run the actual monitoring sketch on a device with a saved upper bound.
namespace example {
struct {
  void begin(int) {}
  int readings = -1;
  void println(const char *) { assert(false); }
  void printf(const char *, int maximum, int available) { assert(maximum == 245 && available == 42); }
  void printf(const char *, int count) { readings = count; }
} Serial;
#include "../examples/PayloadLimits/PayloadLimits.ino"
}

static void monitor() {
  detail::Storage flash;
  uint32_t prior = 0;
  assert(flash.load(false, prior) && flash.reserve(detail::seeed::budgetUs - 100000));
  const int commits = fake::commits;
  example::setup();
  fake::us = detail::coldGuardUs;
  example::loop();
  assert(example::Serial.readings == 5);
  limits(245, 42);
  assert(fake::commits == commits && !fake::erases && !fake::samples && !fake::writes);
}

static void listener() {
  fake::fail = 1;
  assert(Receiver::begin() == -77);
  assert(Radio::maxPayloadBytes() == detail::unavailable);
  assert(Radio::maxPayloadBytesNow() == detail::unavailable);
  assert(Radio::timeUntilSendMs(1) == detail::unavailable);
}

int main(int argc, char **argv) {
  assert(argc == 2);
  if (!strcmp(argv[1], "pauses")) pauses();
  else if (!strcmp(argv[1], "budget")) budget();
  else if (!strcmp(argv[1], "profiles")) profiles();
  else if (!strcmp(argv[1], "recovery")) recovery();
  else if (!strcmp(argv[1], "uncertain")) uncertain();
  else if (!strcmp(argv[1], "wake")) wake();
  else if (!strcmp(argv[1], "listener")) listener();
  else if (!strcmp(argv[1], "monitor")) monitor();
  else assert(false);
}
