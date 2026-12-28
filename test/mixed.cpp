// Exercise periodic and irregular P2P calls together on a fake radio and NVS.
#include <WioSX1262JP.h>
#include <RadioLib.h>
#include <detail/Storage.h>
#include <cassert>

using namespace WioSX1262JP;
constexpr uint32_t limit = detail::seeed::budgetUs;
constexpr uint32_t second = 1000000;

static void defaultMode() {
  assert(!Settings{}.persistAirtime);
  assert(LoRaJP.send("uninitialized").state == TxState::fault);
  assert(LoRaJP.begin() && !LoRaJP.sendIfReady("no timer"));
  assert(!LoRaJP.saveAirtime() && Radio::saveAirtime() == AirtimeSave::disabled);
  assert(LoRaJP.send("").state == TxState::rejected);
  fake::us += detail::coldGuardUs - 1;
  assert(LoRaJP.send("guard").state == TxState::wait && !fake::samples);
  ++fake::us;
  const auto status = LoRaJP.send("status");
  assert(status.state == TxState::sent && !status.airtime.historyComplete);
  assert(status.airtime.remainingUs == limit && !status.report.hourlyUs);
  const uint32_t left = limit - status.report.reservedUs;
  const auto early = LoRaJP.send("alarm");
  assert(early.state == TxState::wait && early.airtime.remainingUs == left);

  fake::us += second;
  fake::rssi = 160;
  assert(LoRaJP.send("alarm").state == TxState::busy);
  fake::rssi = 200;
  fake::us += 2 * second;
  const auto alarm = LoRaJP.send("sensor alarm");
  assert(alarm.state == TxState::sent && alarm.airtime.remainingUs == left);
  fake::us += 57 * second;
  const auto next = LoRaJP.send("status");
  assert(next.state == TxState::sent && fake::writes == 3);
  assert(next.airtime.remainingUs == left - alarm.report.reservedUs);
  assert(!fake::reservations && fake::saves == 1);
  assert(LoRaJP.setSendIntervalMs(60000));
  assert(LoRaJP.send("pause").state == TxState::wait);
  assert(LoRaJP.begin() && LoRaJP.send("pause").state == TxState::wait);
  fake::us = detail::hourUs;
  const auto full = LoRaJP.send("status");
  assert(full.state == TxState::sent && full.airtime.historyComplete);
  assert(full.airtime.remainingUs == next.airtime.remainingUs - next.report.reservedUs);
}

static void timer() {
  assert(LoRaJP.begin());
  fake::us += detail::coldGuardUs;
  const auto inits = fake::inits;
  assert(!LoRaJP.sendIfReady("disabled"));
  assert(!LoRaJP.setSendIntervalMs(-1));
  assert(!LoRaJP.setSendIntervalMs(INT64_MAX));
  assert(!LoRaJP.setSendIntervalMs(uint64_t(UINT32_MAX) + 5000));
  assert(LoRaJP.setSendIntervalMs(60000) && LoRaJP.sendIfReady("first"));
  fake::us += 5 * second;
  fake::now += 5000;
  assert(LoRaJP.send("urgent").state == TxState::sent);
  assert(LoRaJP.setSendIntervalMs(10000));
  assert(!LoRaJP.sendIfReady("early"));
  fake::us += 5 * second;
  fake::now += 5000;
  assert(LoRaJP.sendIfReady("changed"));
  fake::us += 40 * second;
  fake::now += 40000;
  assert(LoRaJP.sendIfReady("late"));
  fake::us += second;
  fake::now += 1000;
  assert(!LoRaJP.sendIfReady("no catch-up"));
  assert(!LoRaJP.setSendIntervalMs(0));
  fake::us += 60 * second;
  fake::now += 60000;
  assert(!LoRaJP.sendIfReady("disarmed"));
  assert(LoRaJP.send("event").state == TxState::sent);
  assert(fake::inits == inits && fake::writes == 5 && !fake::reservations);
  assert(LoRaJP.begin() && !LoRaJP.sendIfReady("no timer"));
}

static void recovered() {
  // A cold boot with only enough room for these two different packets.
  detail::Storage store;
  uint32_t prior;
  const auto statusCost = checkPacket(fake::expected, 20).reservedUs;
  const auto alarmCost = checkPacket(fake::expected, 5).reservedUs;
  assert(store.load(false, prior) && !prior);
  assert(store.reserve(limit - statusCost - alarmCost));
  LoRaJP.setAirtimePersistence(true);
  assert(LoRaJP.begin());
  fake::us += detail::coldGuardUs;
  const auto first = LoRaJP.send("01234567890123456789");
  assert(first.state == TxState::sent && first.airtime.historyComplete);
  assert(first.airtime.remainingUs == statusCost + alarmCost);
  fake::us += second;
  const auto big = LoRaJP.send("01234567890123456789");
  assert(big.state == TxState::budget && !big.attempted);
  assert(big.airtime.remainingUs == alarmCost);
  const auto alarm = LoRaJP.send("alarm");
  assert(alarm.state == TxState::sent && alarm.airtime.remainingUs == alarmCost);
  assert(uint32_t(fake::air) == limit);
  fake::us += 60 * second;
  const auto blocked = LoRaJP.send("status");
  assert(blocked.state == TxState::budget && !blocked.airtime.remainingUs);
  assert(fake::writes == 2);
  // The recovered bound expires. New charges still overlap the window.
  fake::us = detail::hourUs;
  const auto resumed = LoRaJP.send("status");
  assert(resumed.state == TxState::sent && resumed.airtime.historyComplete);
  assert(resumed.airtime.remainingUs == limit - statusCost - alarmCost);
}

int main(int argc, char **argv) {
  fake::expected.periodMs = 0;
  if (argc == 1) defaultMode();
  else if (!strcmp(argv[1], "timer")) timer();
  else recovered();
}
