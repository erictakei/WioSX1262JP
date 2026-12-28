// Exercise fixed airtime steps against an independent rolling history, offline.
#include <detail/History.h>
#include <cassert>
#include <cstdio>
#include <deque>

using namespace WioSX1262JP::detail;
using A = History::Admission;
constexpr uint32_t second = 1000000, packet = 68704;
constexpr uint32_t gap = arib::longPauseUs;

static void fresh() {
  invalidateWake();
  fake::us = fake::air = 0;
  fake::written = false;
  fake::resetReason = fake::storageFail = 0;
  fake::erases = fake::reservations = fake::commits = fake::saves = 0;
}

static void configure(History &h, bool persist = true) {
  assert(h.loadStation(persist ? nvsWriteIntervalSec : 0) && h.begin());
}

static void charge(History &h, uint64_t now, uint32_t us) {
  assert(h.prepare(now, us) == A::ready);
  assert(h.finish(now, now + us, us, gap, 0, true));
}

static void edges() {
  fresh();
  History h;
  configure(h);
  for (int i = 0; i < 4; ++i) charge(h, hourUs + i * second, second / 4);
  assert(fake::reservations == 1 && uint32_t(fake::air) == second);
  // A request one microsecond above the stored bound must be covered first.
  const auto now = hourUs + 4 * second;
  assert(h.prepare(now, 1) == A::ready && uint32_t(fake::air) == 2 * second);
  for (int i = 0; i < 1000; ++i) assert(h.prepare(now, packet) == A::ready);
  assert(fake::reservations == 2);  // Busy requests do not count as launches.
  for (int i = 0; i < 4; ++i) charge(h, now + i * second, second / 4);
  assert(fake::reservations == 2);
  fake::us = now + 4 * second;
  configure(h, false);
  assert(!fake::air && fake::erases == 1);
  charge(h, fake::us, packet);
  fake::us += second;
  configure(h);
  charge(h, fake::us, packet);
  assert(uint32_t(fake::air) == 3 * second);  // Reconfiguration kept all live debt.
  charge(h, 2 * hourUs + minuteUs, packet);
  assert(uint32_t(fake::air) == second && fake::reservations == 4);
}

static void repeatedPowerLoss() {
  fresh();
  constexpr uint32_t attempts = 360;
  for (uint32_t i = 0; i < attempts; ++i) {
    History h;
    configure(h);
    const uint64_t now = i ? coldGuardUs : hourUs;
    assert(h.prepare(now - 1, packet) == A::wait);
    assert(h.prepare(now, packet) == A::ready);
    // Power fails immediately after SetTx. No completion or RTC credit.
    invalidateWake();
    assert(uint32_t(fake::air) == second + i * packet);
  }
  assert(fake::reservations == attempts);
  std::printf("%u single-packet boots: %u us charged, %u us stored.\n",
              attempts, attempts * packet, uint32_t(fake::air));
  History off;
  configure(off, false);
  assert(!fake::air && fake::erases == 1 && fake::saves == 1);
  assert(off.prepare(coldGuardUs - 1, packet) == A::wait);
  charge(off, coldGuardUs, packet);
  History lost;
  configure(lost, false);
  assert(lost.prepare(coldGuardUs - 1, packet) == A::wait && fake::erases == 1);
  WioSX1262JP::AirtimeStatus status;
  assert(lost.prepare(coldGuardUs, packet, &status) == A::ready);
  assert(!status.historyComplete && status.remainingUs == seeed::budgetUs);
  assert(fake::reservations == attempts);
}

// A retained snapshot cannot fill the unknown part of a default cold boot.
// Enabling NVS must wait out exactly that gap and keep recent charges.
static void enableAfterSleep() {
  fresh();
  fake::ticksRtc = 1;
  History ram;
  configure(ram, false);
  charge(ram, coldGuardUs, packet);
  fake::resetReason = ESP_RST_DEEPSLEEP;
  const uint64_t sleep = 7 * minuteUs;
  fake::ticksRtc += sleep / rtcUsPerTick + 1;
  History wake;
  configure(wake);
  WioSX1262JP::AirtimeStatus status;
  const auto missing = hourUs - coldGuardUs - packet - sleep;
  assert(wake.prepare(missing - 1, packet, &status) == A::wait);
  assert(!status.historyComplete && status.remainingUs == seeed::budgetUs - packet);
  assert(!fake::reservations);
  assert(wake.prepare(missing, packet, &status) == A::ready);
  assert(status.historyComplete && status.remainingUs == seeed::budgetUs - packet);
  assert(uint32_t(fake::air) >= 2 * packet);
}

static void expiredPeak() {
  fresh();
  History h;
  configure(h);
  for (int i = 0; i < 12; ++i) charge(h, hourUs + i * second, second / 4);
  assert(uint32_t(fake::air) == 3 * second);
  // Silence alone triggers no flash operation. The first eligible request
  // can lower the peak. An immediately following cold boot uses that bound.
  charge(h, 2 * hourUs + minuteUs, packet);
  assert(uint32_t(fake::air) == second);
  History cold;
  configure(cold);
  charge(cold, coldGuardUs, packet);
  assert(uint32_t(fake::air) == second + packet);
  charge(cold, coldGuardUs + second, packet);
  assert(uint32_t(fake::air) == 2 * second);
}

// A saved peak can survive a long idle period. Never mistake it for spare
// capacity after a power loss. Test both sides of the correction cooldown.
static void correctionDelay() {
  fresh();
  History h;
  constexpr int32_t delaySec = 2 * (hourUs / second);
  assert(h.loadStation(delaySec) && h.begin());
  for (int i = 0; i < 12; ++i) charge(h, hourUs + i * second, second / 4);
  const auto due = hourUs + 8 * second + uint64_t(delaySec) * second;
  assert(h.prepare(due - 1, packet) == A::ready && uint32_t(fake::air) == 3 * second);
  assert(h.prepare(due, packet) == A::ready && uint32_t(fake::air) == second);
  assert(fake::reservations == 4);
  // Another burst must increase the bound even inside that cooldown.
  for (int i = 0; i < 5; ++i) charge(h, due + i * second, second / 4);
  assert(uint32_t(fake::air) == 2 * second && fake::reservations == 5);
}

// A cold reset can preserve an unused bound left by carrier sensing.
// Verify the conservative denial and the exact expiry after recovery.
static void unconfirmedPeak() {
  fresh();
  Storage store;
  uint32_t prior = 0;
  assert(store.load(false, prior) && store.reserve(seeed::budgetUs - 2 * packet));
  History h;
  configure(h);
  charge(h, coldGuardUs, packet);
  assert(h.prepare(coldGuardUs + second, packet) == A::ready);
  assert(uint32_t(fake::air) == seeed::budgetUs);
  // No launch. In RAM the same packet still fits.
  assert(h.prepare(coldGuardUs + second, packet) == A::ready);
  History reboot;
  configure(reboot);
  assert(reboot.prepare(hourUs - 1, 1) == A::budget);
  charge(reboot, hourUs, packet);
  assert(uint32_t(fake::air) == second);
}

// Reference: an ordered queue of individual charges without circular indexing.
// Mixed packet lengths, bursts, idle gaps, busy channels and uncertain SetTx.
// No resets here. Switching persistence must never change a live decision.
static void mixedTraffic() {
  fresh();
  History h;
  bool persist = true;
  configure(h, persist);
  struct Charge { uint64_t end; uint32_t us; };
  std::deque<Charge> ledger;
  uint64_t now = hourUs, total = 0;
  uint32_t rng = 12345;
  auto next = [&]() { rng = rng * 1664525u + 1013904223u; return rng; };
  unsigned sent = 0, blocked = 0, busy = 0;
  for (unsigned i = 0; i < 100000; ++i) {
    if (i % 1733 == 0) {
      fake::us = now;
      persist = !persist;
      configure(h, persist);
    }
    while (!ledger.empty() && ledger.front().end / minuteUs + 60 < now / minuteUs) {
      total -= ledger.front().us;
      ledger.pop_front();
    }
    const uint32_t cost = 40000 + next() % 350000;
    const int writes = fake::reservations;
    const auto decision = h.prepare(now, cost);
    if (!persist) assert(fake::reservations == writes && !fake::air);
    if (total + cost > seeed::budgetUs) {
      assert(decision == A::budget && fake::reservations == writes);
      ++blocked;
    } else {
      assert(decision == A::ready);
      const uint32_t saved = uint32_t(fake::air);
      if (persist) assert(saved >= total + cost && saved <= seeed::budgetUs);
      if (next() % 9 == 0) {
        ++busy;
      } else {
        const bool certain = next() % 13 != 0;
        assert(h.finish(now, certain ? now + cost : now, cost, gap, 0, certain));
        now += cost + gap;
        ledger.push_back({now - gap, cost});
        total += cost;
        ++sent;
      }
    }
    now += next() % second;
    if (i % 3200 == 3199) now += (1 + next() % 90) * minuteUs;
  }
  assert(sent && busy && blocked);
  std::printf("Mixed traffic: %u possible TX, %u busy, %u budget denials.\n",
              sent, busy, blocked);
}

int main() {
  edges();
  repeatedPowerLoss();
  enableAfterSleep();
  expiredPeak();
  correctionDelay();
  unconfirmedPeak();
  mixedTraffic();
}
