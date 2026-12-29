// Exercise a generated mixed .ino on the fake SPI bus, including a busy channel.
#include <RadioLib.h>
#include <cassert>
#include <string>

struct SerialStub {
  void begin(int) {}
  std::string lastLine;
  void println(const char *line) { lastLine = line; }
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
    assert(Serial.lastLine.find("Channel busy") != std::string::npos);
    loop();
    assert(!fake::writes);
    return 0;
  }
  // CLI input requests reports at 0, 10 and 20 seconds with two intervening events.
  assert(streams[0].spacingMs == 10000 && streams[0].remaining == 3);
  unsigned sent = 0;
  const unsigned expected[] = {20, 20, 8, 42, 20};
  for (int tick = 0; running && tick < 25000; ++tick) {
    const uint64_t beforeLoopUs = fake::us;
    loop();
    if (fake::writes > sent) {
      assert(sent < 5 && fake::wireSize == WioSX1262JP::headerSize + expected[sent]);
      if (sent == 0 || sent == 1 || sent == 4) {
        // The two queued events must not shift the final report. The replay
        // checks time after yielding 1 ms, before sensing or sending.
        const uint64_t dueUs = originUs + (sent == 4 ? 2 : sent) * 10000000ULL;
        assert(beforeLoopUs <= dueUs && dueUs - beforeLoopUs <= 1000);
      } else {
        assert(fake::us >= int64_t(originUs) + 10050000);
      }
      ++sent;
    }
  }
  assert(!running && sent == 5);
  assert(Serial.lastLine == "Replay finished");
  loop();
  assert(fake::writes == sent);
}
