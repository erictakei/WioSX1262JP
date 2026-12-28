// Exercise the actual hardware adapter on a simulated bus, including error latching.
#include <WioSX1262JP.h>
#include <RadioLib.h>
#include <initializer_list>

using namespace WioSX1262JP;
int main(int argc, char **) {
  Frame frame;
  assert(Receiver::poll(frame).event == Event::fault);
  if (argc > 1) {
    fake::fail = 2;
    assert(parkForBench() == -77 && fake::gate == LOW);
    assert(Receiver::begin() != 0 && fake::starts == 0);
    fake::fail = 0;
    assert(parkForBench() == 0 && fake::gate == LOW);
    assert(Receiver::poll(frame).event == Event::fault);
    return 0;
  }
  fake::spiOk = false;
  assert(Receiver::begin() != 0);
  fake::spiOk = true;
  fake::fail = 1;
  assert(Receiver::begin() == -77 && fake::gate == LOW);
  fake::fail = 0;
  fake::duringBegin = [] { assert(Receiver::begin() != 0); };
  assert(!Receiver::begin() && !Receiver::begin() && fake::starts == 1);
  assert(parkForBench() != 0 && Receiver::poll(frame).event == Event::idle);
  auto poll = [&]() {
    fake::irq = true;
    return Receiver::poll(frame);
  };
  for (int n : {1, 19, 20, 21, 255}) {
    fake::length = n;
    assert(poll().event == Event::received && frame.length == size_t(n));
    assert(frame.bytes[n - 1] == n && frame.metricsValid);
    assert(frame.rssiDbm == -87.5f && frame.snrDb == -2.75f);
    assert(!fake::irq && fake::gate == HIGH);
  }
  fake::signal = 0;
  assert(poll().event == Event::received && !frame.metricsValid);
  fake::length = 0;
  assert(poll().event == Event::rejected && frame.length == 0);
  fake::length = 20;
  // A previous HeaderErr can survive until the next valid RxDone.
  constexpr int validAfterError = RADIOLIB_SX126X_IRQ_RX_DONE | RADIOLIB_SX126X_IRQ_HEADER_VALID |
                                  RADIOLIB_SX126X_IRQ_HEADER_ERR;
  fake::flags = validAfterError;
  assert(poll().event == Event::received && frame.length == 20);
  for (auto flags : {0x42, 0x22, validAfterError | RADIOLIB_SX126X_IRQ_CRC_ERR}) {
    fake::flags = flags;
    assert(poll().event == Event::rejected && !fake::irq);
  }
  fake::flags = 0;
  assert(poll().event == Event::fault && Receiver::begin() == 0);
  fake::flags = 2;
  fake::crc = false;
  assert(poll().event == Event::rejected);
  fake::crc = true;
  fake::rate = 2;
  assert(poll().event == Event::rejected);
  fake::rate = 1;
  for (auto fail : {3, 4, 0x49, 0x6b, 6, 0x12, 0x13, 0x14, 0x1e}) {
    fake::fail = fail;
    const auto result = poll();
    assert(result.event == Event::fault && result.error == -77);
    assert(!frame.length && !frame.metricsValid && !frame.bytes[0] && fake::gate == LOW);
    fake::fail = 0;
    assert(poll().event == Event::fault);
    assert(!Receiver::begin() && poll().event == Event::received);
  }
}
