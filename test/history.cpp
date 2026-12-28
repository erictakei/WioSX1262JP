// Verify the restart envelope, the zero-write mode and write counts offline.
#include <detail/History.h>
#include <cassert>
#include <initializer_list>

using namespace WioSX1262JP::detail;
using A = History::Admission;
constexpr uint32_t cost = 68704;  // 20 application bytes plus W1
constexpr uint32_t pauseUs = arib::longPauseUs;
constexpr int32_t periodMs = 30000;

static void reset() {
  invalidateWake();
  fake::resetReason = fake::rtcSource = fake::storageFail = 0;
  fake::us = 0;
  fake::ticksRtc = 1;
  fake::air = 0;
  fake::written = false;
  fake::saves = fake::reservations = fake::erases = fake::commits = 0;
}

static void start(History &h, int seconds = nvsWriteIntervalSec) {
  assert(h.loadStation(seconds) && h.begin());
}

static void send(History &h, uint64_t t) {
  assert(h.prepare(t, cost) == A::ready);
  invalidateWake();
  assert(h.finish(t, t + cost, cost, pauseUs, 0, true));
}

static void countWrites(int seconds, int firstHour, int day) {
  reset();
  History h;
  start(h, seconds);
  assert(fake::saves == 1 && fake::commits == 1);
  assert(h.prepare((seconds ? hourUs : coldGuardUs) - 1, cost) == A::wait && !fake::reservations);
  const uint64_t step = uint64_t(periodMs) * 1000;
  for (uint64_t i = 0; i < 24 * hourUs / step; ++i) {
    send(h, hourUs + i * step);
    if (i + 1 == hourUs / step) assert(fake::reservations == firstHour);
  }
  assert(fake::saves == 1 && fake::commits == day + 1 && fake::reservations == day);
}

static void disable() {
  reset();
  History h;
  start(h);
  const uint64_t id = h.station();
  send(h, hourUs);
  assert(id && uint32_t(fake::air) == nvsAirtimeStepUs);
  fake::us = hourUs + cost;
  start(h, 0);
  assert(!fake::air && fake::erases == 1 && h.station() == id);
  start(h, 0);
  assert(h.prepare(fake::us + pauseUs - 1, cost) == A::wait);
  send(h, fake::us + pauseUs);
  assert(fake::commits == 3 && fake::erases == 1 && fake::saves == 1);
  fake::us += pauseUs + cost;
  start(h);
  assert(!fake::air);
  send(h, fake::us + pauseUs);
  assert(uint32_t(fake::air) == nvsAirtimeStepUs);  // Both earlier attempts still count.

  // A cold start in RAM + RTC mode never recovers old flash history.
  fake::us = 0;
  History clearing;
  start(clearing, 0);
  assert(fake::erases == 2 && !fake::air);
  start(clearing);
  assert(clearing.prepare(hourUs - 1, cost) == A::wait);
  send(clearing, hourUs);
  assert(uint32_t(fake::air) == nvsAirtimeStepUs);
  History off;
  start(off, 0);
  assert(!fake::air && fake::erases == 3);
  History reboot;
  start(reboot);
  assert(reboot.station() == id && reboot.prepare(hourUs - 1, cost) == A::wait);
  assert(fake::saves == 1 && !fake::air);
}

static void wake() {
  reset();
  History h;
  start(h, 0);
  const auto id = h.station();
  send(h, hourUs);
  fake::resetReason = ESP_RST_DEEPSLEEP;
  constexpr uint32_t credit = pauseUs / 2;
  fake::ticksRtc += credit / rtcUsPerTick + 1;
  History nap;
  start(nap, 0);
  assert(nap.prepare(pauseUs - credit - 1, cost) == A::wait);
  send(nap, pauseUs - credit);
  for (int i = 0; i < 600; ++i) {
    fake::ticksRtc += 30 * 136000;
    History cycle;
    start(cycle, 0);
    assert(cycle.station() == id);
    send(cycle, 0);
  }
  assert(fake::commits == 1);
  // Re-enable NVS after sleep. It must include the rolling RAM buckets.
  fake::ticksRtc += 30 * 136000;
  History enabled;
  start(enabled);
  send(enabled, 0);
  assert(uint32_t(fake::air) > 120 * cost && uint32_t(fake::air) < 240 * cost);
  assert(fake::reservations == 1);
  History clear;
  start(clear, 0);
  retained.inverse[0] ^= 1;
  History broken;
  start(broken, 0);
  assert(broken.prepare(coldGuardUs - 1, cost) == A::wait);
  assert(broken.prepare(coldGuardUs, cost) == A::ready);
  send(broken, hourUs);
  --fake::ticksRtc;
  History backward;
  start(backward, 0);
  assert(backward.prepare(coldGuardUs - 1, cost) == A::wait);
  assert(backward.prepare(coldGuardUs, cost) == A::ready);
  send(backward, hourUs);
  fake::rtcSource = 1;
  History clock;
  start(clock, 0);
  assert(clock.prepare(coldGuardUs - 1, cost) == A::wait);
  assert(clock.prepare(coldGuardUs, cost) == A::ready);
}

static void interrupted() {
  reset();
  History h;
  start(h);
  // Before sensing or SetTx, all possible RF must be covered on flash.
  assert(h.prepare(hourUs, cost) == A::ready);
  assert(fake::reservations == 1 && uint32_t(fake::air) == nvsAirtimeStepUs);
  for (int i = 0; i < 50; ++i) assert(h.prepare(hourUs, cost) == A::ready);
  assert(fake::reservations == 1);  // Busy calls reuse the same headroom.
  invalidateWake();
  fake::resetReason = ESP_RST_DEEPSLEEP;
  History reboot;
  start(reboot);
  assert(reboot.prepare(coldGuardUs - 1, cost) == A::wait);
  send(reboot, coldGuardUs);
  assert(uint32_t(fake::air) == nvsAirtimeStepUs + cost);
  const uint64_t t = coldGuardUs + cost + pauseUs;
  assert(reboot.prepare(t, cost) == A::ready);
  assert(reboot.finish(t, t + 10, cost, pauseUs, 0, false));
  assert(reboot.prepare(t + 10 + cost + pauseUs - 1, cost) == A::wait);
  assert(reboot.prepare(t + 10 + cost + pauseUs, cost) == A::ready);
  assert(!retained.valid);

  fake::resetReason = 0;
  History large;
  start(large, INT32_MAX);
  assert(large.prepare(coldGuardUs, cost) == A::ready);
  assert(uint32_t(fake::air) == 2 * nvsAirtimeStepUs + cost);
  Storage store;
  uint32_t prior;
  assert(store.load(false, prior) && store.reserve(seeed::budgetUs));
  History full;
  start(full);
  assert(full.prepare(hourUs - 1, 1) == A::budget);
  send(full, hourUs);
  assert(uint32_t(fake::air) == nvsAirtimeStepUs);  // Expired full debt can shrink.
  assert(full.prepare(1, 1) == A::clock && !full.begin());
}

static void legacy() {
  reset();
  History h;
  start(h, 0);
  const uint64_t id = h.station();
  // Simulate an older record with embedded airtime. Clearing must retain the ID.
  const uint32_t embedded[] = {cost, ~cost};
  memcpy(fake::blob + sizeof(id), embedded, sizeof(embedded));
  History migrated;
  start(migrated, 0);
  assert(migrated.station() == id && fake::saves == 2 && !fake::erases);
  assert(migrated.prepare(coldGuardUs - 1, cost) == A::wait);
  assert(migrated.prepare(coldGuardUs, cost) == A::ready);
  fake::us = hourUs - 1;
  start(migrated, 0);
  assert(migrated.station() == id && fake::commits == 2);
  send(migrated, hourUs);
  assert(fake::commits == 2);
}

static void restartBoundary() {
  reset();
  History h;
  start(h, 30);
  // Keep an honest full hour of reservations across RTC and NVS transitions.
  constexpr uint32_t packet = 300000;
  constexpr uint64_t step = 3000000;
  uint64_t t = hourUs;
  for (int i = 0; i < 1200; ++i, t += step) {
    assert(h.prepare(t, packet) == A::ready);
    assert(h.finish(t, t + packet, packet, pauseUs, 0, true));
  }
  assert(uint32_t(fake::air) == seeed::budgetUs);
  assert(h.prepare(t, 1) == A::budget);
  fake::resetReason = ESP_RST_DEEPSLEEP;
  fake::ticksRtc += (step - packet) / rtcUsPerTick + 1;
  History off;
  start(off, 0);
  assert(!fake::air && off.prepare(0, 1) == A::budget);
  start(off, 300);
  assert(off.prepare(minuteUs - 1, 1) == A::budget);
  send(off, minuteUs);
  assert(uint32_t(fake::air) == seeed::budgetUs - 20 * packet + nvsAirtimeStepUs);
  // Ordinary resets must ignore retained RTC even when its timestamp advances.
  fake::resetReason = 0;
  fake::ticksRtc += hourUs / rtcUsPerTick + 1;
  History reboot;
  start(reboot);
  assert(reboot.prepare(coldGuardUs - 1, cost) == A::wait);
  send(reboot, coldGuardUs);
  assert(uint32_t(fake::air) == seeed::budgetUs - 20 * packet + nvsAirtimeStepUs + cost);
}

static void faults() {
  reset();
  History h;
  assert(!h.loadStation(-1) && !fake::saves);
  start(h);
  for (int fail : {1, 2, 5}) {
    fake::storageFail = fail;
    History bad;
    assert(!bad.loadStation(0));
  }
  fake::storageFail = 0;
  fake::blob[12] ^= 1;
  assert(!h.loadStation(0));
  fake::blob[12] ^= 1;
  for (int fail : {3, 4}) {
    History fault;
    start(fault);
    fake::storageFail = fail;
    assert(fault.prepare(hourUs, cost) == A::fault && !fake::air);
    fake::storageFail = 0;
    assert(!fault.loadStation(300));  // No read-back credit after failed commit.
  }
  send(h, hourUs);
  fake::air ^= 1;
  History corrupt;
  assert(!corrupt.loadStation(300));
  fake::air ^= 1;
  for (int fail : {3, 4}) {
    fake::storageFail = fail;
    History fault;
    assert(!fault.loadStation(0) && fake::air && !fake::erases);
  }
  fake::storageFail = 0;
  fake::written = false;  // Lost ID invalidates RTC and orphaned flash credit.
  fake::resetReason = ESP_RST_DEEPSLEEP;
  History lost;
  start(lost);
  assert(!fake::air && lost.prepare(hourUs - 1, cost) == A::wait);
}

int main() {
  countWrites(0, 0, 0);
  for (int seconds : {30, 60, 300, 600, INT32_MAX}) countWrites(seconds, 9, 9);
  disable();
  wake();
  interrupted();
  legacy();
  restartBoundary();
  faults();
}
