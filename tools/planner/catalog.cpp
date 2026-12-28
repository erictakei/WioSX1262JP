// Generate offline planner data with the firmware's own packet checks. No radio.
#include "WioSX1262JP.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>

using namespace WioSX1262JP;
namespace policy = WioSX1262JP::detail;
constexpr int capacity = maxFrameSize - headerSize;
constexpr int slowMs = 60000;  // Search ceiling, checked for each usable size.

static bool fits(Report r) {
  return !r.has(Level::error) && !r.has(Level::unsupported);
}

// The current uniform-frame projection is monotone in period. Keep the actual
// transition under test. A pulse of mixed-size traffic needs live history.
static int minimumPeriod(Settings s, int bytes) {
  int lo = 0, hi = slowMs;
  while (hi - lo > 1) {
    s.periodMs = (hi + lo) / 2;
    if (fits(checkPacket(s, bytes))) hi = s.periodMs;
    else lo = s.periodMs;
  }
  s.periodMs = hi;
  if (!fits(checkPacket(s, bytes))) std::abort();
  s.periodMs = hi - 1;
  if (fits(checkPacket(s, bytes))) std::abort();
  return hi;
}

static void sizes(Settings s, bool rejected) {
  s.periodMs = slowMs;
  std::printf("[");
  bool exhausted = false;
  for (int n = 1; n <= capacity; ++n) {
    const Report r = checkPacket(s, n);
    if (!fits(r)) {
      if (!r.has(Issue::burst)) std::abort();
      if (rejected) {
        // Never reconstruct timing in JS. An early airtime rejection has no reservation.
        std::printf("%s[%u,%u]", exhausted ? "," : "", unsigned(r.airtimeUs), unsigned(r.reservedUs));
      }
      exhausted = true;
      continue;
    }
    if (exhausted || !r.reservedUs || !r.has(Level::verify)) std::abort();
    if (rejected) continue;
    // Keep the source-based ideal pause distinct from physical driver overhead.
    Settings frame = s;
    frame.payloadBytes = n + headerSize;
    const Report nominal = checkFrame(frame);
    if (!fits(nominal) || nominal.airtimeUs != r.airtimeUs) std::abort();
    // Both pause modes come from the firmware, including period checks.
    Settings extended = s;
    extended.tenfoldPause = true;
    const Report extra = checkPacket(extended, n);
    if (!fits(extra) || extra.reservedUs != r.reservedUs ||
        extra.requiredPauseUs != r.minPauseUs) std::abort();
    std::printf("%s[%u,%u,%u,%d,%u,%u,%d]", n == 1 ? "" : ",", unsigned(r.airtimeUs),
                unsigned(r.reservedUs), unsigned(r.minPauseUs), minimumPeriod(s, n),
                unsigned(nominal.minPauseUs), unsigned(extra.minPauseUs), minimumPeriod(extended, n));
  }
  std::printf("]");
}

static void profile(Settings s, policy::seeed::Band band, int senseUs) {
  s.bandwidthKHz = band.bandwidthKHz;
  s.senseUs = senseUs;
  s.senseWidthKHz = policy::arib::unitKHz * (s.bandwidthKHz == 125 ? 1 : 2);
  const int center = s.bandwidthKHz == 125 ? policy::frequencyKHz : 923300;
  std::printf(R"({"bw":%d,"sense":%d,"width":%d,"center":%d,"channels":[)",
              int(s.bandwidthKHz), senseUs, int(s.senseWidthKHz), center);
  bool first = true;
  for (int f = band.firstKHz; f <= band.lastKHz; f += policy::arib::unitKHz) {
    s.frequencyKHz = f;
    if (!fits(checkPacket(s, 1))) continue;
    // Check the advertised powers against each channel and dwell pair.
    for (int dbm = policy::minPowerDbm; dbm <= policy::seeed::maxPowerDbm; ++dbm) {
      auto request = s;
      request.powerDbm = dbm;
      if (!fits(checkPacket(request, 1))) std::abort();
    }
    std::printf("%s%d", first ? "" : ",", f);
    first = false;
  }
  s.frequencyKHz = center;
  if (!fits(checkPacket(s, 1))) std::abort();
  const bool pair = s.bandwidthKHz == policy::seeed::wide.bandwidthKHz;
  const bool shortDwell = s.senseUs < policy::arib::longSenseUs;
  const auto limit = pair && shortDwell ? policy::arib::shortPairExclusiveUs : policy::seeed::burstExclusiveUs;
  std::printf("],\"limit\":%u", unsigned(limit));
  // Each list uses one fixed mode. Current timing depends on BW, SF, CR,
  // dwell category and length. Only channels passing this mode are listed.
  for (bool rejected : {false, true}) {
    std::printf(",\"%s\":{", rejected ? "rejected" : "sizes");
    for (int sf = 7; sf <= 12; ++sf) {
      s.sf = sf;
      for (int cr = 5; cr <= 8; ++cr) {
        s.codingRate = cr;
        std::printf("%s\"%d/%d\":", sf == 7 && cr == 5 ? "" : ",", sf, cr);
        sizes(s, rejected);
      }
    }
    std::printf("}");
  }
  std::printf("}");
}

int main() {
  Settings s;
  std::printf(R"({"version":"%u.%u.%u","header":%d,"capacity":%d,"hourUs":%llu,)",
              version >> 16, (version >> 8) & 255u, version & 255u, int(headerSize), capacity,
              static_cast<unsigned long long>(policy::hourUs));
  std::printf(R"("sf":%d,"cr":%d,)", int(s.sf), int(s.codingRate));
  std::printf(R"("budget":%u,"settle":%u,"guard":%u,"preamble":%d,"power":%d,"powers":[)",
              unsigned(policy::seeed::budgetUs), unsigned(policy::settleUs),
              unsigned(policy::coldGuardUs), int(s.preamble), int(s.powerDbm));
  for (int p = policy::minPowerDbm; p <= policy::seeed::maxPowerDbm; ++p) {
    std::printf("%s%d", p == policy::minPowerDbm ? "" : ",", p);
  }
  std::printf("],\"profiles\":[");
  bool first = true;
  for (int sense : {int(s.senseUs), 1000}) {
    for (auto band : {policy::seeed::narrow, policy::seeed::wide}) {
      if (!first) std::printf(",");
      profile(s, band, sense);
      first = false;
    }
  }
  std::puts("]}");
}
