// Stress the current firmware and model a full rolling ledger using the fake bus.
#include <WioSX1262JP.h>
#include <RadioLib.h>
#include <detail/History.h>
#include <cassert>
#include <algorithm>
using namespace WioSX1262JP;

static void flood() {
  Settings s;
  s.periodMs = 483;  // Smallest whole-ms period for "hello" in the default profile.
  fake::expected = s;
  assert(!Radio::begin(s));
  fake::us += detail::hourUs;
  static int64_t launch;
  fake::duringTx = [] { launch = fake::us; };
  const auto tx = Radio::send("hello");
  assert(tx.state == TxState::sent && tx.report.reservedUs == 48219);
  assert(tx.report.minPauseUs == 50000 && fake::writes == 1);
  const auto deadline = std::max(launch + s.periodMs * 1000, fake::us + tx.report.minPauseUs);
  const auto samples = fake::samples;
  // All calls land before the deadline, even the last. No new carrier sensing.
  const int64_t end = fake::us;
  constexpr int calls = 1000000;
  for (int i = 0; i < calls; ++i) {
    fake::us = end + (deadline - end) * i / calls;
    assert(Radio::send("hello").state == TxState::wait);
  }
  assert(fake::us == deadline - 1 && fake::samples == samples && fake::writes == 1);
  ++fake::us;
  assert(Radio::send("hello").state == TxState::sent && fake::writes == 2);
}

static void injectedBudget() {
  using History = detail::History;
  using Result = History::Admission;
  History h;
  fake::us = 0;
  assert(h.loadStation(0) && h.begin());
  constexpr uint64_t minute = 60000000;
  const uint64_t t = detail::hourUs;
  // Synthetic prior charges bypass normal admission only in this unit test.
  // One small charge in each of the first two minutes, then a near-full ledger.
  assert(h.finish(t, t, 50000, 0, 0, true));
  assert(h.finish(t + minute, t + minute, 50000, 0, 0, true));
  const auto now = t + 2 * minute;
  for (int i = 0; i < 1199; ++i) assert(h.finish(now, now, 300000, 0, 0, true));
  assert(h.prepare(now + 1, 200000) == Result::ready);
  assert(h.prepare(now + 1, 200001) == Result::budget);
  assert(h.prepare(t + 61 * minute, 250001) == Result::budget);
  assert(h.prepare(t + 62 * minute - 1, 250001) == Result::budget);
  assert(h.prepare(t + 62 * minute, 250001) == Result::ready);
}

int main() {
  flood();
  injectedBudget();
}
