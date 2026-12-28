// Check explicit shutdown saves against automatic pre-TX NVS coverage.
#include <WioSX1262JP.h>
#include <RadioLib.h>
#include <detail/History.h>
#include <cassert>

using namespace WioSX1262JP;
constexpr uint32_t second = 1000000;

static void recover(uint32_t used) {
  // A fresh driver, with no RTC credit, sees only the persisted record.
  const auto before = fake::us;
  fake::us = 0;
  detail::History boot;
  assert(boot.loadStation(detail::nvsWriteIntervalSec) && boot.begin());
  AirtimeStatus status;
  assert(boot.prepare(detail::coldGuardUs - 1, 1, &status) == detail::History::Admission::wait);
  assert(status.historyComplete && status.remainingUs == detail::seeed::budgetUs - used);
  fake::us = before;
}

int main(int argc, char **) {
  assert(!LoRaJP.saveAirtime() && Radio::saveAirtime() == AirtimeSave::unavailable);
  LoRaJP.setAirtimePersistence(true);
  assert(LoRaJP.begin() && LoRaJP.setSendIntervalMs(60000));
  assert(!LoRaJP.saveAirtime() && Radio::saveAirtime() == AirtimeSave::incomplete);
  assert(!fake::reservations);
  fake::us += detail::hourUs;
  // Every SetTx must already be covered. A nested save cannot lower that bound.
  fake::duringTx = [] {
    const auto covered = fake::air;
    assert(covered && Radio::saveAirtime() == AirtimeSave::busy);
    assert(!LoRaJP.saveAirtime() && fake::air == covered);
  };
  assert(LoRaJP.sendIfReady("hello"));
  const auto first = checkPacket(Settings{}, 5).reservedUs;
  assert(fake::reservations == 1 && uint32_t(fake::air) == second);
  fake::us += 5 * second;
  const auto event = LoRaJP.send("urgent event");
  assert(event.state == TxState::sent && fake::reservations == 1);
  const uint32_t charged = first + event.report.reservedUs;
  const auto peak = fake::air;
  if (argc > 1) {
    fake::storageFail = 4;  // Lost commit must leave the earlier ceiling intact.
    assert(!LoRaJP.saveAirtime() && fake::air == peak);
    fake::storageFail = 0;
    assert(!LoRaJP.begin() && Radio::saveAirtime() == AirtimeSave::unavailable);
    assert(LoRaJP.send("blocked").state == TxState::fault && fake::writes == 2);
    return 0;
  }

  // Request an exact save inside the automatic correction cooldown.
  assert(LoRaJP.saveAirtime() && uint32_t(fake::air) == charged);
  assert(Radio::saveAirtime() == AirtimeSave::unchanged && LoRaJP.saveAirtime());
  assert(fake::reservations == 2 && fake::writes == 2);
  recover(charged);
  assert(!LoRaJP.sendIfReady("timer unchanged"));
  assert(LoRaJP.send("pause").state == TxState::wait);
  fake::us += second;
  fake::rssi = 160;
  assert(LoRaJP.send("busy").state == TxState::busy);
  assert(fake::reservations == 3 && uint32_t(fake::air) == second);
  assert(Radio::saveAirtime() == AirtimeSave::saved && uint32_t(fake::air) == charged);

  // A later transmission needs fresh coverage. Repeated saves must not clear debt.
  fake::rssi = 200;
  const auto later = LoRaJP.send("later");
  assert(later.state == TxState::sent && uint32_t(fake::air) == second);
  assert(LoRaJP.saveAirtime() && uint32_t(fake::air) == charged + later.report.reservedUs);
  fake::us += detail::hourUs + detail::minuteUs;
  assert(LoRaJP.saveAirtime() && fake::air && uint32_t(fake::air) == 0);
  recover(0);
  assert(LoRaJP.saveAirtime() && fake::saves == 1 && !fake::erases);
  LoRaJP.setNvsWriteIntervalSec(0);
  assert(LoRaJP.begin() && !LoRaJP.saveAirtime() && !fake::air);
  assert(fake::saves == 1 && fake::erases == 1);
}
