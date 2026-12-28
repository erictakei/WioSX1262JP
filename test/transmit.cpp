// Exercise the real transaction code with a mock bus, clock and persistent flash.
#include <WioSX1262JP.h>
#include <RadioLib.h>
#include <detail/Transmit.h>
#include <initializer_list>
#include <climits>

using namespace WioSX1262JP;

static void checkW1() {
  static_assert(stationIdBytes == 4 && headerSize == 5, "W1 overhead");
  static_assert(stationId(0x1234, 0x5678) == 0x12345678u);
  static_assert(networkId(0x12345678u) == 0x1234 && deviceId(0x12345678u) == 0x5678);
  static_assert(stationId(65535, 65535) == UINT32_MAX);
  static_assert(stationId(1, 0) == 65536 && stationId(0, 1) == 1);
  Frame wire;
  const uint8_t data[] = {0x00, 0xfe};
  const uint8_t expected[] = {0xa1, 0x78, 0x56, 0x34, 0x12, 0, 0xfe};
  // Use the high word when the saved low word is zero.
  for (auto saved : {0xaabbccdd12345678ULL, 0x1234567800000000ULL}) {
    assert(detail::encode(wire, detail::wireStation(saved), data, sizeof(data)));
    assert(wire.length == sizeof(expected) && !memcmp(wire.bytes, expected, sizeof(expected)));
    assert(detail::decode(wire) && wire.station == 0x12345678u);
    assert(wire.length == sizeof(data) && !memcmp(wire.bytes, data, sizeof(data)));
  }
  // Application bytes cannot stand in for the ID, even on a long packet.
  const uint8_t body[20] = {1};
  assert(!detail::encode(wire, 0, body, sizeof(body)));
  memcpy(wire.bytes, expected, sizeof(expected));
  for (size_t n = 0; n <= headerSize; ++n) {
    wire.length = n;
    assert(!detail::decode(wire));
  }
  wire.length = sizeof(expected);
  // Reject every other family/version pair, even with a valid ID and body.
  for (unsigned value = 0; value < 256; ++value) {
    if (value == expected[0]) continue;
    wire.bytes[0] = uint8_t(value);
    assert(!detail::decode(wire));
  }
  wire.bytes[0] = expected[0];
  memset(wire.bytes + 1, 0, 4);
  assert(!detail::decode(wire));
}

static void checkStationSelection() {
  Settings s;
  fake::expected = s;
  fake::duringTx = nullptr;
  fake::rssi = 200;
  const int saves = fake::saves;
  auto expectStation = [](uint32_t id) {
    fake::us += 31000000;
    assert(Radio::send("x").state == TxState::sent);
    Frame frame;
    fake::echo = fake::irq = true;
    fake::flags = RADIOLIB_SX126X_IRQ_RX_DONE;
    fake::length = fake::wireSize;
    assert(Radio::poll(frame).event == Event::received);
    assert(frame.station == id && frame.length == 1 && frame.bytes[0] == 'x');
  };
  assert(!Radio::begin(s, 0x12345678u));
  expectStation(0x12345678u);
  assert(!Radio::begin(s, UINT32_MAX));
  assert(Radio::send("x").state == TxState::wait);  // A new ID gives no time credit.
  expectStation(UINT32_MAX);
  assert(!Radio::begin(s, 0, 7));
  expectStation(7);
  fake::wire[3] = 1;  // Network 0 is a real group, never a wildcard.
  fake::irq = true;
  Frame out;
  out.station = 123;
  assert(Radio::poll(out).event == Event::rejected && !out.station && !out.length);
  assert(!Radio::begin(s, 7));  // A flat ID does not opt into group filtering.
  fake::irq = true;
  assert(Radio::poll(out).event == Event::received && out.station == 0x10007u);
  assert(Radio::begin(s, 0, 0) == -30005 && Radio::send("x").state == TxState::fault);
  assert(Radio::begin(s, 65536, 1) == -30005 && Radio::begin(s, 1, -1) == -30005);
  assert(Radio::begin(s, 1, 0x100000001ULL) == -30005);
  assert(Radio::begin(s, 0) && Radio::send("x").state == TxState::fault);
  assert(Radio::begin(s, -1) && Radio::begin(s, 0x100000001ULL));
  uint32_t id = 1;
  assert(!Radio::begin(s, &id));
  id = 2;  // The driver must have copied the value.
  expectStation(1);
  assert(!Radio::begin(s, nullptr));
  expectStation(0x2a2a2a2au);
  assert(!Radio::begin(s));
  expectStation(0x2a2a2a2au);
  assert(fake::saves == saves);
}

int main() {
  checkW1();
  Settings s;
  assert(Radio::send("x").state == TxState::fault);
  for (int threshold : {INT_MIN, -127, -85, -81, -79, 0, INT_MAX}) {
    s.busyDbm = threshold;
    assert(Radio::begin(s) && !fake::inits && !fake::writes);
  }
  s = {};
  s.senseUs = 127;
  assert(Radio::begin(s) && !fake::inits && !fake::writes);
  s = {};
  s.powerDbm = 11;
  assert(Radio::begin(s) && !fake::inits);
  s = {};
  s.frequencyKHz = INT_MAX;
  assert(Radio::begin(s) && !fake::inits);
  s = {};
  s.periodMs = 100;
  assert(Radio::begin(s) && !fake::inits);
  s = {};
  fake::storageFail = 1;
  assert(Radio::begin(s) && !fake::inits);
  fake::storageFail = 0;
  fake::fail = 7;
  assert(Radio::begin(s) && !fake::writes);
  fake::fail = 0;
  s.persistAirtime = true;  // Missing history must block opt-in TX.
  s.periodMs = 1000;
  fake::expected = s;
  assert(!Radio::begin(s));
  assert(Receiver::begin() && parkForBench());
  s.powerDbm = 50;  // Mutation after begin cannot reach the radio.
  assert(Radio::send("hello").state == TxState::wait);
  fake::us = detail::hourUs - 1;
  assert(Radio::send("hello").state == TxState::wait);
  ++fake::us;
  uint8_t bytes[251] = {1, 0, 2};
  assert(Radio::send(nullptr, 1).report.has(Issue::buffer));
  assert(Radio::send(bytes, 0).state == TxState::rejected);
  assert(Radio::send(bytes, SIZE_MAX).state == TxState::rejected);
  assert(Radio::send(bytes, 251).state == TxState::rejected);
  assert(Radio::send(bytes, 240).report.has(Issue::hourly));
  assert(!fake::samples && !fake::writes);
  for (int raw : {159, 160}) {  // -79.5 and -80 dBm both prevent TX.
    fake::rssi = raw;
    assert(Radio::send("hi").state == TxState::busy && fake::gate == HIGH);
    assert(!fake::writes);
  }
  fake::rssi = 200;
  fake::gap = 501;
  assert(Radio::send("hi").state == TxState::stale);
  fake::gap = 50;
  fake::stageDelay = 5001;
  assert(Radio::send("hi").state == TxState::stale);
  fake::stageDelay = 1000;
  fake::busy = true;
  assert(Radio::send("hi").state == TxState::stale);
  fake::busy = false;
  assert(!fake::writes);
  fake::duringTx = [] { assert(Radio::send("nested").state == TxState::fault); };
  fake::rssi = 161;  // -80.5 dBm clears the fixed threshold.
  const auto sent = Radio::send(bytes, 3);
  assert(sent.state == TxState::sent && sent.attempted && !sent.error);
  assert(fake::gate == HIGH && fake::writes == 1 && fake::ticks == sent.report.timeoutTicks);
  assert(fake::wireSize == 8 && !memcmp(fake::wire + headerSize, bytes, 3));
  assert(fake::samples >= 121 && fake::width == 125);
  assert(Radio::send("x").state == TxState::wait);

  Frame rx;
  fake::flags = 2;
  fake::length = fake::wireSize;
  fake::irq = fake::echo = true;
  assert(Radio::poll(rx).event == Event::received);
  assert(rx.station == 0x2a2a2a2au && rx.length == 3 && !memcmp(rx.bytes, bytes, 3));
  fake::wire[0] = 0;
  fake::irq = true;
  assert(Radio::poll(rx).event == Event::rejected && !rx.length && !rx.station);

  s = {};
  s.bandwidthKHz = 250;
  s.frequencyKHz = 923300;
  s.senseWidthKHz = 400;
  s.senseUs = 128;
  s.powerDbm = 10;
  s.busyDbm = -80;
  s.codingRate = 6;
  s.sf = 8;
  s.preamble = 10;
  fake::expected = s;
  assert(!Radio::begin(s) && Radio::send("next").state == TxState::wait);
  fake::us += 1000000;
  s.senseUs = 4999;
  fake::expected = s;
  assert(!Radio::begin(s));
  assert(Radio::send("next").state == TxState::stale && fake::writes == 1);
  s.senseUs = 128;
  fake::expected = s;
  assert(!Radio::begin(s));
  fake::gap = 129;
  assert(Radio::send("next").state == TxState::stale && fake::writes == 1);
  fake::gap = 50;
  fake::rssi = 160;
  assert(Radio::send("next").state == TxState::busy);
  fake::rssi = 161;
  assert(Radio::send("next").state == TxState::sent && fake::writes == 2);
  s.busyDbm = -85;
  assert(Radio::begin(s) && Radio::send("x").state == TxState::fault);
  assert(fake::writes == 2);
  s.busyDbm = -80;
  s.powerDbm = 22;
  assert(Radio::begin(s) && Radio::send("x").state == TxState::fault);

  fake::expected = s = {};
  fake::rssi = 200;
  for (int fail : {8, 9, 10, 11, 0x15, 4}) {
    fake::us += 31000000;
    assert(!Radio::begin(s));
    fake::fail = fail;
    auto tx = Radio::send("test");
    assert(tx.state == TxState::fault && !tx.attempted && fake::gate == LOW);
    fake::fail = 0;
    assert(Radio::send("test").state == TxState::fault);
  }
  for (int raw : {0, 255}) {
    assert(!Radio::begin(s));
    fake::rssi = raw;
    assert(Radio::send("x").state == TxState::fault);
  }
  assert(fake::writes == 2);
  fake::rssi = 200;
  for (int fail : {0x83, 0x12, 6, 90, 91}) {
    assert(!Radio::begin(s));
    fake::us += 31000000;
    fake::done = fail != 90;
    fake::txFlags = fail == 91 ? 0x201 : 1;
    fake::fail = fail;
    const auto tx = Radio::send("test");
    assert(tx.state == TxState::fault && tx.attempted && tx.error);
    assert(fake::gate == LOW);
    fake::fail = 0;
    assert(!Radio::begin(s) && Radio::send("test").state == TxState::wait);
  }
  assert(fake::writes == 7);
  fake::done = true;
  fake::txFlags = 1;
  fake::duringTx = [] { fake::us += 6000; };
  fake::us += 31000000;
  const auto late = Radio::send("test");
  assert(late.state == TxState::fault && late.attempted && late.error == -30011);
  assert(fake::writes == 8 && !fake::warmStandby && !fake::onIrqRead);
  assert(!Radio::begin(s) && Radio::send("test").state == TxState::wait);
  fake::us += 31000000;
  fake::duringTx = [] { fake::us += 50000; };
  const auto stalled = Radio::send("test");
  assert(stalled.state == TxState::fault && stalled.attempted && stalled.error == -30011);
  assert(fake::writes == 9 && !fake::warmStandby && !fake::onIrqRead);
  assert(!Radio::begin(s) && Radio::send("test").state == TxState::wait);
  checkStationSelection();

  // A failed durable reservation must prevent even the first RSSI sample.
  s = {};
  fake::expected = s;
  s.persistAirtime = false;
  assert(!Radio::begin(s) && !fake::air);
  s.persistAirtime = true;
  assert(!Radio::begin(s));
  fake::us += 31000000;
  const auto before = fake::writes;
  const auto samples = fake::samples;
  fake::storageFail = 4;
  const auto blocked = Radio::send("fail closed");
  assert(!blocked.attempted && blocked.state == TxState::fault && blocked.error == -30007);
  assert(fake::writes == before && fake::samples == samples && !fake::air);
}
