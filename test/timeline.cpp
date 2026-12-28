// Cross-check each predicted retry against the actual RAM ledger with a fake clock.
#include <detail/History.h>
#include <detail/Payload.h>
#include <cassert>
#include <iostream>

using namespace WioSX1262JP;
namespace d = WioSX1262JP::detail;

int main() {
  Settings s;
  s.periodMs = 0;
  std::cin >> s.frequencyKHz >> s.bandwidthKHz >> s.senseUs >> s.senseWidthKHz
           >> s.sf >> s.codingRate >> s.powerDbm >> s.preamble >> s.tenfoldPause;
  d::History history;
  assert(history.loadStation(0) && history.begin());
  constexpr uint64_t zero = d::hourUs;  // Idle, aligned to a ledger minute.
  uint64_t end = zero, peak = 0;
  uint64_t requested, expected, bytes;
  int32_t expectedLimit;
  while (std::cin >> requested >> expected >> bytes >> expectedLimit) {
    const Report report = checkPacket(s, bytes);
    assert(!report.has(Level::error) && !report.has(Level::unsupported));
    const auto cost = report.reservedUs;
    // Only recheck when the previous synchronous call could have returned.
    uint64_t now = zero + requested * 1000;
    // A queued request has no slot. Otherwise compare the JS prediction
    // with the same read-only snapshot and size search used on the radio.
    if (now < end) {
      assert(expectedLimit == 0);
      now = ((end + 999) / 1000) * 1000;
    } else {
      const auto available = history.availableNowUs(now);
      assert(available >= 0 && d::payloadLimit(s, uint32_t(available)) == expectedLimit);
    }
    const auto wait = history.timeUntilSendMs(now, cost);
    assert(wait >= 0);
    now += uint64_t(wait) * 1000;
    assert(now == zero + expected * 1000);
    AirtimeStatus status;
    assert(history.prepare(now, cost, &status) == d::History::Admission::ready);
    const uint64_t charged = d::seeed::budgetUs - status.remainingUs + cost;
    if (charged > peak) peak = charged;
    end = now + d::settleUs + s.senseUs + cost;
    assert(history.finish(now, end, cost, report.minPauseUs, 0, true));
  }
  assert(peak && std::cin.eof());
  std::cout << peak << " " << end - zero << "\n";
}
