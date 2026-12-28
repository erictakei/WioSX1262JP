// Exercise a generated mixed .ino on the fake SPI bus, including a busy channel.
#include <RadioLib.h>
#include <cassert>

struct SerialStub {
  void begin(int) {}
  void println(const char *) {}
  void printf(const char *, ...) {}
} Serial;
#include "TrafficPlan.ino"

int main(int argc, char **) {
  setup();
  assert(running);
  loop();
  assert(!fake::writes && checkAgainUs >= WioSX1262JP::detail::hourUs);
  // A cold start without a bound waits before starting the relative clock.
  fake::us = checkAgainUs;
  if (argc > 1) {
    fake::rssi = 160;
    loop();
    assert(!running && !fake::writes && fake::samples);
    loop();
    assert(!fake::writes);
    return 0;
  }
  unsigned sent = 0;
  const unsigned expected[] = {20, 20, 8, 42, 20};
  for (int tick = 0; running && tick < 25000; ++tick) {
    loop();
    if (fake::writes > sent) {
      assert(sent < 5 && fake::wireSize == WioSX1262JP::headerSize + expected[sent]);
      assert(fake::us >= int64_t(originUs) + (sent == 4 ? 20000000 : sent ? 10000000 : 0));
      ++sent;
    }
  }
  assert(!running && sent == 5);
  loop();
  assert(fake::writes == sent);
}
