// Check the Arduino consumer against the same policy as the direct LoRa API.
#include <WioLoRaWANJP.h>
#include <cassert>
#include <initializer_list>

using namespace WioSX1262JP;

static Report compare(Settings radio, int32_t length) {
  const Report uplink = WioLoRaWANJP::reviewUplink(radio, length);
  radio.payloadBytes = length;
  const Report direct = check(radio);
  assert(uplink.airtimeUs == direct.airtimeUs && uplink.minPauseUs == direct.minPauseUs);
  assert(!uplink.hourlyUs && uplink.has(Issue::schedule) && !direct.has(Issue::schedule));
  for (unsigned i = 0; i < unsigned(Issue::count); ++i) {
    const auto issue = Issue(i);
    switch (issue) {
      case Issue::period:
      case Issue::pause:
      case Issue::hourly:
        assert(!uplink.has(issue));
        break;
      case Issue::schedule:
        break;
      default:
        assert(uplink.has(issue) == direct.has(issue));
    }
  }
  return uplink;
}

int main() {
  Settings s;
  s.frequencyKHz = 923400;
  s.periodMs = 0;  // A single uplink cannot imply a repetition period.
  assert(compare(s, 23).airtimeUs == 61696);
  const auto join = WioLoRaWANJP::planUplink(s, 23);
  const auto p2p = checkPacket(Settings{}, 23 - headerSize);
  assert(join.reservedUs == p2p.reservedUs && join.timeoutTicks == p2p.timeoutTicks);
  assert(join.has(Issue::schedule) && !join.has(Issue::period));
  assert(WioLoRaWANJP::planUplink(s, SIZE_MAX).has(Issue::length));
  const Report data = compare(s, 33);
  assert(data.airtimeUs == 71936 && data.has(Level::verify));
  assert(!data.has(Level::error) && !data.has(Level::unsupported));
  for (int length : {-1, 0, 256, 257}) assert(compare(s, length).has(Issue::length));

  s.busyDbm = -85;
  assert(compare(s, 23).has(Issue::threshold));
  assert(!WioLoRaWANJP::planUplink(s, 23).timeoutTicks);
  s.busyDbm = -80;
  s.powerDbm = 14;
  s.frequencyKHz = 923300;
  s.senseUs = 127;
  s.periodMs = 100;
  const Report bad = compare(s, 20);
  assert(bad.has(Issue::power) && bad.has(Issue::frequency) && bad.has(Issue::senseDuration));
  s = {};
  s.bandwidthKHz = 250;
  s.frequencyKHz = 922300;
  s.sf = 12;
  const Report wide = compare(s, 33);
  assert(wide.has(Issue::groupBoundary) && wide.has(Issue::senseWidth) && wide.has(Issue::burst));
}
