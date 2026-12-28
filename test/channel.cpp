// Manual tuning with the simulated Wio. No SPI hardware, RF or persistent storage.
#include <WioSX1262JP.h>
#include <RadioLib.h>
#include <detail/History.h>
#include <cassert>
#include <cstring>
#include <initializer_list>

using namespace WioSX1262JP;

static void simple() {
  assert(Radio::setChannel(38) < 0 && Radio::getChannel() < 0);
  assert(LoRaJP.getChannel() == 37 && LoRaJP.getFrequencyKHz() == 923200);
  assert(!LoRaJP.setChannel(99) && !LoRaJP.begin());
  assert(!LoRaJP.getChannel() && !LoRaJP.getFrequencyKHz());
  assert(!LoRaJP.setChannel(39));  // Outside the 6 ms sensing profile.
  assert(LoRaJP.setChannel(24) && LoRaJP.getFrequencyKHz() == 920600);
  assert(!fake::inits && !fake::commits && !fake::starts);
  fake::expected.periodMs = 0;
  fake::expected.frequencyKHz = 920600;
  LoRaJP.setNetworkId(1234);
  LoRaJP.setDeviceId(1);
  assert(LoRaJP.begin() && fake::tunedMHz == 920.6f);
  const int commits = fake::commits;
  fake::irq = true;
  assert(LoRaJP.setChannel(24));  // Same channel preserves a pending packet.
  assert(!LoRaJP.setChannel(-1) && !LoRaJP.setChannel(39));
  assert(!LoRaJP.setChannel(INT64_MAX) && !LoRaJP.setChannel(INT64_MIN));
  assert(!LoRaJP.setChannel((int64_t(1) << 32) + 37));
  assert(fake::irq && !fake::retunes && fake::listening && LoRaJP.getChannel() == 24);
  assert(LoRaJP.setChannel(37) && !fake::irq && fake::listening);
  assert(LoRaJP.timeUntilSendMs(5) > 0 && !fake::samples);

  fake::us = detail::coldGuardUs;
  assert(LoRaJP.setSendIntervalMs(60000));
  fake::duringTx = [] {
    assert(!LoRaJP.setChannel(38) && Radio::getChannel() < 0);
  };
  assert(LoRaJP.sendIfReady("hello"));
  fake::duringTx = nullptr;
  const auto wait = LoRaJP.timeUntilSendMs(5);
  assert(wait == 50 && LoRaJP.setChannel(38));
  assert(LoRaJP.getChannel() == 38 && LoRaJP.getFrequencyKHz() == 923400);
  assert(fake::tunedMHz == 923.4f && fake::listening && fake::inits == 1);
  assert(LoRaJP.timeUntilSendMs(5) == wait && fake::commits == commits);
  const auto early = LoRaJP.send("hello");
  assert(early.state == TxState::wait);
  assert(early.airtime.remainingUs == detail::seeed::budgetUs - early.report.reservedUs);

  // The project ID and receive filter survive the switch.
  fake::flags = RADIOLIB_SX126X_IRQ_RX_DONE;
  fake::length = fake::wireSize;
  fake::echo = fake::irq = true;
  assert(LoRaJP.receive() && LoRaJP.senderId() == stationId(1234, 1));
  fake::wire[4] ^= 1;
  fake::irq = true;
  assert(!LoRaJP.receive());
  fake::us += uint64_t(wait) * 1000;
  assert(!LoRaJP.sendIfReady("early"));
  fake::rssi = 160;
  assert(LoRaJP.send("alarm").state == TxState::busy && fake::writes == 1);
  fake::rssi = 200;
  fake::now = 60000;
  fake::us += detail::minuteUs;
  assert(LoRaJP.sendIfReady("scheduled") && fake::writes == 2);
  fake::expected.frequencyKHz = 923400;
  assert(LoRaJP.begin() && LoRaJP.getChannel() == 38);
}

static void grid() {
  for (int bw : {125, 250}) {
    for (int dwell : {128, 4999, 5000, 6000}) {
      auto &s = fake::expected;
      s.bandwidthKHz = bw;
      s.senseWidthKHz = bw == 125 ? 200 : 400;
      s.frequencyKHz = bw == 125 ? 923200 : 923300;
      s.senseUs = dwell;
      s.payloadBytes = 25;
      s.periodMs = 1000;
      assert(Radio::begin(s) == 0);
      for (int channel = 23; channel <= 62; ++channel) {
        const int first = dwell < 5000 ? 33 : 24;
        const int last = (dwell < 5000 ? 61 : 38) - (bw == 250);
        const bool ok = channel >= first && channel <= last && !(bw == 250 && channel == 32);
        const int before = Radio::getChannel();
        const auto retunes = fake::retunes;
        const auto frequency = 920600 + (channel - 24) * 200 + (bw == 250 ? 100 : 0);
        assert(Radio::setChannel(channel) == (ok ? 0 : -30005));
        assert(Radio::getChannel() == (ok ? channel : before));
        if (ok) {
          assert(Radio::getFrequencyKHz() == frequency && fake::tunedMHz == frequency / 1000.0f);
        } else assert(fake::retunes == retunes);
        assert(fake::listening && Radio::timeUntilSendMs(19) < 0 && Radio::timeUntilSendMs(20) >= 0);
      }
    }
  }
  assert(!fake::writes && !fake::samples);
  fake::us = detail::coldGuardUs;
  assert(Radio::send("01234567890123456789").state == TxState::sent);
  const auto wait = Radio::timeUntilSendMs(20);
  assert(wait > 50 && Radio::setChannel(35) == 0 && Radio::timeUntilSendMs(20) == wait);
}

static void faults() {
  for (int failure : {4, 12, 6, 3}) {  // Standby, tune, IRQ clear, RX restart.
    assert(LoRaJP.begin());
    fake::fail = failure;
    assert(!LoRaJP.setChannel(38));
    assert(LoRaJP.getChannel() == -77 && LoRaJP.getFrequencyKHz() == -77);
    assert(fake::gate == LOW && !LoRaJP.setChannel(37));
    assert(!LoRaJP.setSendIntervalMs(60000));
    assert(LoRaJP.send("alarm").state == TxState::fault && !fake::writes);
    fake::fail = 0;
  }
  assert(LoRaJP.begin() && LoRaJP.getChannel() == 37 && fake::listening);
}

int main(int argc, char **argv) {
  assert(argc == 2);
  if (!strcmp(argv[1], "simple")) simple();
  else if (!strcmp(argv[1], "grid")) grid();
  else if (!strcmp(argv[1], "faults")) faults();
  else if (!strcmp(argv[1], "raw")) {
    assert(Receiver::begin() == 0);
    assert(Radio::setChannel(38) < 0 && !fake::retunes && fake::listening);
  } else assert(false);
}
