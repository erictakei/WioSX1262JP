// Check the live wait query against actual send decisions on fake hardware.
// Search RAM-only copies independently to catch early or late bucket releases.
#include <WioSX1262JP.h>
#include <RadioLib.h>
#include <detail/History.h>
#include <cassert>
#include <cstdio>
#include <cstring>

using namespace WioSX1262JP;
using detail::History;
using Admission = History::Admission;
constexpr uint32_t usPerMs = 1000;
constexpr uint32_t conversionMs = 150;
constexpr uint32_t minuteMs = detail::minuteUs / usPerMs;
constexpr uint32_t startupMs = detail::coldGuardUs / usPerMs;

static Report packet(size_t bytes) {
  Settings settings;
  settings.periodMs = 0;  // On demand. The sketch timer has no say in this check.
  return checkPacket(settings, bytes);
}

// prepare() advances clock state and can write flash. Never run this search on
// a live device or with persistence enabled. No new policy arithmetic here.
struct RamTrace {
  History history;
  RamTrace() { assert(history.loadStation(0) && history.begin()); }

  int32_t referenceMs(uint64_t now, size_t bytes) const {
    const Report plan = packet(bytes);
    assert(!plan.has(Level::error) && !plan.has(Level::unsupported));
    const int commits = fake::commits;
    auto fits = [&](uint32_t delayMs) {
      History copy = history;
      const auto result = copy.prepare(now + uint64_t(delayMs) * usPerMs, plan.reservedUs);
      assert(result == Admission::wait || result == Admission::budget || result == Admission::ready);
      assert(fake::commits == commits);
      return result == Admission::ready;
    };
    uint32_t lo = 0, hi = (detail::hourUs + 2 * detail::minuteUs) / usPerMs;
    assert(fits(hi));
    while (lo < hi) {
      const uint32_t mid = lo + (hi - lo) / 2;
      if (fits(mid)) hi = mid;
      else lo = mid + 1;
    }
    assert(fits(lo) && (!lo || !fits(lo - 1)));
    assert(lo <= INT32_MAX);
    assert(history.timeUntilSendMs(now, plan.reservedUs) == int32_t(lo));
    return int32_t(lo);
  }
};

static void greenhouse() {
  RamTrace trace;
  fake::expected.periodMs = 0;
  assert(LoRaJP.timeUntilSendMs(4) == detail::unavailable);
  assert(LoRaJP.begin());
  constexpr char reading[] = "T=19";
  constexpr size_t bytes = sizeof reading - 1;
  const int commits = fake::commits, starts = fake::starts;
  const int32_t waitMs = LoRaJP.timeUntilSendMs(bytes);
  assert(waitMs == int32_t(startupMs) && waitMs == trace.referenceMs(0, bytes));
  assert(LoRaJP.timeUntilSendMs(0) < 0 && LoRaJP.timeUntilSendMs(SIZE_MAX) < 0);
  // Include the W1 envelope exactly once and check the hardware timeout too.
  assert(LoRaJP.timeUntilSendMs(245) == waitMs && LoRaJP.timeUntilSendMs(246) == -30005);
  fake::us = detail::coldGuardUs - 1;
  assert(LoRaJP.timeUntilSendMs(bytes) == 1 && trace.referenceMs(fake::us, bytes) == 1);
  fake::us = uint64_t(waitMs) * usPerMs;
  assert(LoRaJP.timeUntilSendMs(bytes) == 0 && trace.referenceMs(fake::us, bytes) == 0);
  assert(!fake::writes && !fake::samples && fake::starts == starts && fake::commits == commits);
  // Start just one conversion after the known wait. The real send rechecks.
  fake::us += conversionMs * usPerMs;
  const auto tx = LoRaJP.send(reading);
  assert(tx.state == TxState::sent && !tx.airtime.historyComplete);
  assert(fake::writes == 1 && fake::wireSize == bytes + headerSize);
  std::printf("Weather request at %u ms after one conversion.\n", waitMs + conversionMs);
}

static void changed() {
  fake::expected.periodMs = 0;
  assert(LoRaJP.begin());
  fake::us = detail::coldGuardUs;
  assert(LoRaJP.setSendIntervalMs(minuteMs));
  assert(LoRaJP.timeUntilSendMs(12) == 0);
  // A short alert finishes during conversion. The next request must wait.
  fake::us += 100000;
  fake::duringTx = [] { assert(Radio::timeUntilSendMs(12) == -30001); };
  assert(LoRaJP.sendIfReady("door"));
  const auto end = fake::us;
  fake::us = detail::coldGuardUs + conversionMs * usPerMs;
  assert(fake::us >= end);
  const char *updated = "01234567890123456789";
  const int32_t wait = LoRaJP.timeUntilSendMs(strlen(updated));
  assert(wait > 0);
  const auto deferred = LoRaJP.send(updated);
  assert(deferred.state == TxState::wait && !deferred.attempted && fake::writes == 1);
  assert(wait == (end + deferred.report.minPauseUs - fake::us + usPerMs - 1) / usPerMs);
  fake::us = end + deferred.report.minPauseUs;
  // The direct query ignores the sketch timer and does not consume its slot.
  assert(LoRaJP.timeUntilSendMs(strlen(updated)) == 0);
  assert(!LoRaJP.sendIfReady(updated) && fake::writes == 1);
  fake::rssi = 160;
  const auto busy = LoRaJP.send(updated);
  assert(busy.state == TxState::busy && !busy.attempted && fake::writes == 1);
  assert(LoRaJP.timeUntilSendMs(strlen(updated)) == 0);
}

static void batches(uint64_t offset) {
  RamTrace trace;
  const uint64_t minute = detail::minuteUs, now = offset + 2 * minute;
  // Synthetic bucket contents for a boundary test, not a physical TX schedule.
  // Leave 100 ms. Two older buckets release another 2 ms and 3 ms.
  auto charge = [&](uint64_t at, uint32_t us) {
    assert(trace.history.finish(at, at, us, 0, 0, true));
  };
  charge(offset, 2000);
  charge(offset + minute, 3000);
  for (int i = 0; i < 1199; ++i) charge(now, 300000);
  charge(now, 195000);
  assert(packet(42).reservedUs == 99422 && packet(43).reservedUs == 104547);
  assert(trace.referenceMs(now, 42) == 0);
  assert(trace.referenceMs(now, 43) == 60 * minuteMs);
  assert(trace.referenceMs(now + 59 * minute, 43) == minuteMs);
  assert(trace.referenceMs(now + 60 * minute - 1, 43) == 1);
  assert(trace.referenceMs(now + 60 * minute, 43) == 0);
  // Probes did not advance the actual history clock or debit a packet.
  AirtimeStatus status;
  assert(trace.history.prepare(now, packet(42).reservedUs, &status) == Admission::ready);
  assert(status.remainingUs == 100000);
}

static void recovery() {
  History history;
  assert(history.loadStation(detail::nvsWriteIntervalSec) && history.begin());
  const uint32_t cost = packet(20).reservedUs;
  assert(history.timeUntilSendMs(0, cost) == int32_t(detail::hourUs / usPerMs));
  assert(history.timeUntilSendMs(detail::hourUs - 1, cost) == 1);
  assert(history.timeUntilSendMs(detail::hourUs, cost) == 0);
  assert(history.timeUntilSendMs(detail::hourUs, cost) == 0);
  assert(history.prepare(detail::coldGuardUs, cost) == Admission::wait);
  assert(history.prepare(detail::hourUs - 1, cost) == Admission::wait);
  assert(!fake::reservations);
  // Overlapping startup and recovery waits end together at the later deadline.
  // Calling prepare as a query would commit flash even without a launch.
  assert(history.prepare(detail::hourUs, cost) == Admission::ready);
  assert(fake::reservations == 1 && !fake::writes && !fake::samples);
}

static void restored() {
  // Simulate a cold boot with a valid saved bound and 100 ms free.
  detail::Storage flash;
  uint32_t prior = 0;
  assert(flash.load(false, prior) && flash.reserve(detail::seeed::budgetUs - 100000));
  LoRaJP.setAirtimePersistence(true);
  fake::expected.periodMs = 0;
  assert(LoRaJP.begin());
  const int commits = fake::commits;
  fake::us = detail::coldGuardUs;
  assert(LoRaJP.timeUntilSendMs(42) == 0);
  assert(LoRaJP.timeUntilSendMs(43) == int32_t(detail::hourUs / usPerMs - startupMs));
  fake::us = detail::hourUs - 1;
  assert(LoRaJP.timeUntilSendMs(43) == 1);
  ++fake::us;
  assert(LoRaJP.timeUntilSendMs(43) == 0);
  assert(fake::commits == commits && !fake::writes && !fake::samples);
  assert(LoRaJP.send("door").state == TxState::sent);
}

static void period() {
  static int64_t issued = 0;
  fake::duringTx = [] { issued = fake::us; };
  fake::expected.payloadBytes = headerSize + 4;
  assert(Radio::begin(fake::expected) == 0);
  fake::us = detail::coldGuardUs;
  assert(Radio::timeUntilSendMs(3) == -30005);
  assert(Radio::timeUntilSendMs(4) == 0);
  assert(Radio::send("door").state == TxState::sent);
  const auto end = fake::us;
  fake::us = end - 1;
  assert(Radio::timeUntilSendMs(4) == -30006);  // Do not latch a query error.
  fake::us = issued + int64_t(fake::expected.periodMs) * usPerMs - 1;
  assert(Radio::timeUntilSendMs(4) == 1);
  assert(Radio::send("door").state == TxState::wait);
  ++fake::us;
  assert(Radio::timeUntilSendMs(4) == 0);
  fake::fail = 10;
  assert(Radio::send("door").state == TxState::fault);
  assert(Radio::timeUntilSendMs(4) == -77);
}

int main(int argc, char **argv) {
  assert(argc == 2);
  if (!strcmp(argv[1], "weather")) greenhouse();
  else if (!strcmp(argv[1], "changed")) changed();
  else if (!strcmp(argv[1], "batches")) {
    batches(0);
    batches((2 * detail::Timeline::slots - 1) * detail::minuteUs);  // Wrap the ring.
  }
  else if (!strcmp(argv[1], "restored")) restored();
  else if (!strcmp(argv[1], "period")) period();
  else if (!strcmp(argv[1], "recovery")) recovery();
  else assert(false);
}
