// Boundary checks for the certificate grids, packet math, timing and offline bench.
#include <WioSX1262JP.h>
#include <Arduino.h>
#include <cassert>
#include <climits>
#include <cstring>
#include <initializer_list>
using namespace WioSX1262JP;

int main() {
  Settings s;
  assert(check(s).has(Issue::length));
  s.payloadBytes = 20;
  const Report base = check(s);
  assert(!base.has(Level::error) && !base.has(Level::unsupported) && base.has(Level::verify));
  assert(base.airtimeUs == 56576 && base.hourlyUs == 6789120 && base.minPauseUs == 50000);
  assert(s.busyDbm == -80);
  for (int dbm = -128; dbm <= 0; ++dbm) {
    s.busyDbm = dbm;
    const bool rejected = dbm != -80;
    assert(check(s).has(Issue::threshold) == rejected);
    assert(checkFrame(s).has(Issue::threshold) == rejected);
    assert(checkPacket(s, 15).has(Issue::threshold) == rejected);
    assert(planUplink(s).has(Issue::threshold) == rejected);
    assert((planUplink(s).timeoutTicks == 0) == rejected);
  }
  s.busyDbm = -80;
  for (int us : {INT_MIN, 0, 127, 128, 4999, 5000, 6000, 20000, 20001, INT_MAX}) {
    s.senseUs = us;
    assert(check(s).has(Issue::senseDuration) == (us < 128));
    assert(checkFrame(s).has(Issue::dwellRange) == (us > 20000));
    assert((checkPacket(s, 15).timeoutTicks != 0) == (us >= 128 && us <= 20000));
  }
  s.senseUs = 128;
  assert(check(s).minPauseUs == 2001);
  s.senseUs = 5000;
  assert(check(s).minPauseUs == 50000);
  s = {};
  // LoRaWAN study examples at this PHY. Include the complete PHY payload.
  assert(timeOnAirUs(23) == 61696 && timeOnAirUs(33) == 71936);
  assert(!timeOnAirUs(0) && !timeOnAirUs(256) && !timeOnAirUs(SIZE_MAX));
  for (int n = 1; n <= 255; ++n) {
    s.payloadBytes = n;
    const auto report = check(s);
    assert(report.airtimeUs == timeOnAirUs(n));
    assert(!report.has(Level::unsupported));
  }
  s.payloadBytes = 20;
  for (auto bw : {125, 250}) {
    s.bandwidthKHz = bw;
    s.senseWidthKHz = bw == 250 ? 400 : 200;
    int centers = 0;
    for (int f = 920500; f <= 928100; f += 100) {
      s.frequencyKHz = f;
      if (!check(s).has(Issue::frequency)) ++centers;
    }
    assert(centers == (bw == 250 ? 37 : 38));
  }
  s.frequencyKHz = 922300;
  assert(check(s).has(Issue::groupBoundary));
  s.frequencyKHz = 923200;
  assert(check(s).has(Issue::frequency));
  s.frequencyKHz = 923300;
  s.senseUs = 128;
  s.sf = 11;
  assert(check(s).has(Issue::burst));
  s = {};
  s.payloadBytes = 20;
  s.senseUs = 127;
  s.powerDbm = 22;
  s.busyDbm = -79;
  s.senseWidthKHz = 125;
  const auto bad = check(s);
  assert(bad.has(Issue::senseDuration) && bad.has(Issue::threshold) &&
         bad.has(Issue::power) && bad.has(Issue::senseWidth));
  s = {};
  s.payloadBytes = 20;
  s.senseUs = 128;
  s.powerDbm = 10;
  s.busyDbm = -80;
  assert(!check(s).has(Level::error) && !check(s).has(Level::unsupported));
  s.frequencyKHz = 922200;
  s.senseUs = 4999;
  assert(check(s).has(Issue::channelMode));
  s.senseUs = 5000;
  assert(!check(s).has(Issue::channelMode));
  s.frequencyKHz = 923600;
  assert(check(s).has(Issue::channelMode));
  s.senseUs = 4999;
  assert(!check(s).has(Issue::channelMode));
  s.sf = 12;
  assert(check(s).airtimeUs == 1318912 && check(s).has(Issue::burst));
  s.sf = 10;
  assert(check(s).airtimeUs == 370688 && check(s).minPauseUs == 3706880);
  s.periodMs = 4077;
  assert(check(s).has(Issue::pause));
  s.periodMs = 4078;
  assert(!check(s).has(Issue::pause));
  s.sf = 7;
  s.periodMs = 58;
  assert(check(s).has(Issue::pause));
  s.periodMs = 59;
  assert(!check(s).has(Issue::pause) && check(s).has(Issue::hourly));
  s.periodMs = 700;
  assert(check(s).hourlyUs == 5143ULL * 56576);
  s.periodMs = INT_MAX;
  assert(check(s).hourlyUs == 56576);
  s.periodMs = -1;
  s.sf = INT_MIN;
  s.frequencyKHz = INT_MIN;
  assert(check(s).has(Issue::period) && check(s).has(Issue::frequency) && !check(s).airtimeUs);

  s = {};
  auto packet = checkPacket(s, 9);
  assert(packet.airtimeUs == 46336 && packet.reservedUs == 53344);
  assert(packet.minPauseUs == 50000);
  s.periodMs = 103;
  assert(checkPacket(s, 9).has(Issue::pause));
  s.periodMs = 104;
  assert(!checkPacket(s, 9).has(Issue::pause) && checkPacket(s, 9).has(Issue::hourly));
  s.periodMs = 533;
  assert(checkPacket(s, 9).has(Issue::hourly));
  s.periodMs = 534;
  assert(!checkPacket(s, 9).has(Level::error));
  s = {};
  assert(packet.timeoutTicks == 3286 && packet.hourlyUs == 120 * 53344ULL);
  assert(checkPacket(s, SIZE_MAX).has(Issue::length));
  assert(checkPacket(s, 251).has(Issue::length));
  assert(checkPacket(s, 250).has(Issue::burst));  // 399616 us plus timeout margin
  assert(!checkPacket(s, 250).has(Issue::length));
  assert(!checkPacket(s, 230).has(Level::error));
  s.senseUs = INT_MAX;
  assert(checkPacket(s, 9).has(Issue::dwellRange));
  s = {};
  s.payloadBytes = 20;
  assert(!checkPacket(s, 15).has(Issue::frameSize));
  assert(checkPacket(s, 14).has(Issue::frameSize));  // The older envelope filled 20 bytes here.
  s.preamble = 342;
  assert(!checkFrame(s).has(Issue::burst) && planUplink(s).has(Issue::burst));
  s = {};
  s.senseUs = 128;
  s.preamble = 144;
  assert(checkPacket(s, 9).minPauseUs == 2001);
  s.preamble = 152;
  assert(checkPacket(s, 9).minPauseUs == checkPacket(s, 9).reservedUs * 10);
  s.bandwidthKHz = 250;
  s.senseWidthKHz = 400;
  s.frequencyKHz = 923300;
  s.preamble = 335;
  assert(checkPacket(s, 15).has(Issue::burst));

  // Every PHY length and supported rate, both timing regimes and bandwidths.
  for (int bw : {125, 250}) for (int dwell : {128, 5000})
  for (int sf = 7; sf <= 12; ++sf) for (int cr = 5; cr <= 8; ++cr) {
    s = {};
    s.bandwidthKHz = bw;
    s.frequencyKHz = bw == 125 ? 923200 : 923300;
    s.senseWidthKHz = bw == 125 ? 200 : 400;
    s.sf = sf;
    s.codingRate = cr;
    s.senseUs = dwell;
    for (size_t n = 1; n <= 255; ++n) {
      const auto r = planUplink(s, n);
      const uint32_t limit = bw == 250 && dwell == 128 ? 200000 : 400000;
      assert(r.airtimeUs && !r.has(Level::unsupported));
      if (r.has(Level::error)) {
        assert(r.has(Issue::burst) && r.airtimeUs + 7016 >= limit);
        continue;
      }
      assert(r.timeoutTicks && r.timeoutTicks * 1000 >= (r.airtimeUs + 5000) * 64);
      assert(r.reservedUs >= r.airtimeUs + 7000 && r.reservedUs < limit);
      assert(r.minPauseUs > 2000 && (dwell == 128 || r.minPauseUs >= 50000));
      assert(r.minPauseUs == (dwell >= 5000 ? 50000u :
             bw == 125 && r.reservedUs > 200000 ? 10 * r.reservedUs : 2001u));
      if (n > headerSize) assert(checkPacket(s, n - headerSize).reservedUs == r.reservedUs);
    }
  }

  Bench bench;
  Frame copy;
  uint8_t bytes[23] = {1, 0, 3};
  assert(bench.simulate("abc", copy) == Simulation::invalid);
  fake::now = UINT32_MAX - 100;
  s = {};
  s.periodMs = 1100;
  bench.begin(s);
  fake::now += 1099;
  assert(bench.simulate("abc", copy) == Simulation::waiting);
  ++fake::now;
  assert(bench.simulate(bytes, 23, copy) == Simulation::simulated);
  assert(copy.length == 23 && copy.bytes[2] == 3 && !copy.metricsValid);
  assert(bench.simulate("abc", copy) == Simulation::waiting && copy.length == 0);
  fake::now += 1100;
  assert(bench.simulate("abc", copy) == Simulation::simulated);
  assert(!memcmp(copy.bytes, "abc", 3) && fake::gate == -1);
  s.powerDbm = 11;
  bench.begin(s);
  assert(bench.simulate("a", copy) == Simulation::blocked);
}
