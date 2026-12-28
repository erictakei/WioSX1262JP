// Run the Arduino examples on a mock clock, bus and serial interface. No RF.
#include <WioSX1262JP.h>
#include <RadioLib.h>
#include <string>

constexpr int HEX = 16;
struct Monitor {
  uint32_t id = 0;
  bool alert = false;
  bool available() { return alert; }
  char read() { assert(alert); alert = false; return '!'; }
  void print(uint32_t value, int base) { assert(base == HEX); id = value; }
  void print(const char *s) { text += s; }
  std::string text;
  void begin(int baud) { assert(baud == 115200); }
  void println(const char *s = "") { text += s; text += '\n'; }
  void printf(const char *format, ...) { text += format; }
} Serial;

namespace sender {
#include "../examples/SimpleSender/SimpleSender.ino"
}
namespace receiver {
#include "../examples/SimpleReceiver/SimpleReceiver.ino"
}
namespace mixed {
#include "../examples/MixedTraffic/MixedTraffic.ino"
}
namespace duplex {
#include "../examples/SendReceive/SendReceive.ino"
}

int main(int argc, char **argv) {
  constexpr int64_t minute = 60000000;
  constexpr int64_t cold = WioSX1262JP::detail::coldGuardUs;
  fake::expected.periodMs = minute / 1000;
  if (argc == 2 && !strcmp(argv[1], "mixed")) {
    fake::expected.periodMs = 0;
    mixed::setup();
    Serial.alert = true;
    mixed::loop();
    assert(!fake::writes && mixed::alertPending);
    fake::us += cold;
    mixed::loop();
    assert(fake::writes == 1 && !mixed::alertPending);
    assert(fake::wireSize == 10 && !memcmp(fake::wire + 5, "alarm", 5));
    fake::us += minute;
    fake::now = 60000;
    mixed::loop();
    assert(fake::writes == 2 && !memcmp(fake::wire + 5, "status", 6));
    Serial.alert = true;
    mixed::loop();  // The mandatory pause still applies.
    assert(fake::writes == 2 && mixed::alertPending);
    fake::us += 5000000;
    fake::now += 5000;
    mixed::loop();
    assert(fake::writes == 3 && !mixed::alertPending && !fake::air);
    // The alarm neither consumes nor postpones the next status slot.
    fake::us += 55000000;
    fake::now += 55000;
    mixed::loop();
    assert(fake::writes == 4 && !memcmp(fake::wire + 5, "status", 6));
  } else if (argc == 2 && !strcmp(argv[1], "first-busy")) {
    // Even a busy first check consumes the first slot. Nothing is queued.
    sender::setup();
    fake::us += cold;
    fake::rssi = 160;
    assert(!LoRaJP.sendIfReady("busy") && fake::samples && !fake::writes);
    const int samples = fake::samples;
    fake::rssi = 200;
    fake::us += minute;
    fake::now += 59999;
    assert(!LoRaJP.sendIfReady("early") && fake::samples == samples && !fake::writes);
    ++fake::now;
    assert(LoRaJP.sendIfReady("next") && fake::writes == 1);
    assert(fake::wireSize == 9 && !memcmp(fake::wire + 5, "next", 4));
    // A successful attempt starts another full interval, even on the next loop.
    const int afterSend = fake::samples;
    assert(!LoRaJP.sendIfReady("duplicate"));
    assert(fake::samples == afterSend && fake::writes == 1);
  } else if (argc == 1) {
    assert(!LoRaJP.sendIfReady("uninitialized"));
    assert(!LoRaJP.setSendIntervalMs(60000) && !LoRaJP.sendIfReady("invalid"));
    fake::now = UINT32_MAX - 500;
    sender::setup();
    const int64_t start = fake::us;
    // Initialization can succeed before the first send is allowed. Text supplied
    // during the startup wait must never replace the sketch's first "hello".
    assert(!LoRaJP.sendIfReady("too early"));
    assert(!fake::samples && !fake::writes);
    // Starting the loop does not skip the guard or wait a whole period.
    fake::us += cold - 10000;
    for (int n = 0; n < 400 && fake::us < start + cold; ++n) {
      sender::loop();
      assert(!fake::samples && !fake::writes);
    }
    assert(fake::us >= start + cold);
    sender::loop();
    assert(fake::writes == 1 && fake::wireSize == 10);
    assert(fake::us < start + cold + 100000);
    assert(fake::wire[0] == 0xa1 && !memcmp(fake::wire + 5, "hello", 5));
    assert(fake::wire[1] == 1 && fake::wire[2] == 0);
    assert(fake::wire[3] == 0xd2 && fake::wire[4] == 4);
    assert(Serial.text == "TxDone\n");

    // Drive both clocks separately. No early sensing, even on millis() wrap.
    const int samples = fake::samples;
    fake::us += minute;
    fake::now += 59999;
    sender::loop();
    assert(fake::samples == samples && fake::writes == 1);
    fake::rssi = 160;  // Busy at exactly -80 dBm.
    ++fake::now;
    sender::loop();
    assert(fake::samples > samples && fake::writes == 1);
    const int busySamples = fake::samples;
    fake::rssi = 200;
    fake::us += minute;
    fake::now += 59999;
    sender::loop();
    assert(fake::samples == busySamples && fake::writes == 1);
    ++fake::now;
    sender::loop();
    assert(fake::writes == 2);

    receiver::setup();
    assert(!LoRaJP.sendIfReady("receiver"));
    fake::length = fake::wireSize;
    fake::echo = fake::irq = true;
    fake::flags = RADIOLIB_SX126X_IRQ_RX_DONE;
    Serial.text.clear();
    fake::wire[4] ^= 1;  // Same Device ID, another Network ID.
    receiver::loop();
    assert(Serial.text.empty() && !LoRaJP.senderId() && !*LoRaJP.message());
    fake::wire[4] ^= 1;
    fake::irq = true;
    receiver::loop();
    assert(Serial.id == 0x04d20001u && Serial.text == "  hello\n");
    assert(!LoRaJP.receive() && !LoRaJP.senderId() && !*LoRaJP.message());

    // A text API must not silently truncate binary data or overrun the frame.
    fake::wire[6] = 0;
    fake::irq = true;
    assert(!LoRaJP.receive() && !LoRaJP.senderId() && !*LoRaJP.message());
    fake::length = sizeof(fake::wire);
    const auto capacity = sizeof(fake::wire) - WioSX1262JP::headerSize;
    memset(fake::wire + WioSX1262JP::headerSize, 'z', capacity);
    fake::irq = true;
    assert(LoRaJP.receive() && strlen(LoRaJP.message()) == capacity);
    fake::wire[0] = 0;
    fake::irq = true;
    assert(!LoRaJP.receive() && !*LoRaJP.message() && !LoRaJP.senderId());
    WioSX1262JP::SimpleRadio partial;
    partial.setNetworkId(1234);
    assert(!partial.begin());
    partial.setDeviceId(1);
    assert(partial.begin());
    partial.setDeviceId(65536);
    assert(!partial.begin() && !partial.sendIfReady("invalid"));
    partial.setNetworkId(-1);
    partial.setDeviceId(2);
    assert(!partial.begin());
    assert(fake::writes == 2);

    // Defaults save only the identity. Opting in cannot fill a missing hour.
    assert(!fake::air && fake::saves == 1 && !fake::erases);
    LoRaJP.setAirtimePersistence(true);
    assert(LoRaJP.begin() && LoRaJP.setSendIntervalMs(60000));
    assert(!LoRaJP.sendIfReady("no coverage"));
    fake::us += WioSX1262JP::detail::hourUs;
    assert(LoRaJP.sendIfReady("cover usage"));

    // Setter alone does not touch flash. Only a valid initialization can clear it.
    assert(fake::air && fake::saves == 1 && !fake::erases);
    LoRaJP.setAirtimePersistence(false);
    assert(fake::air && !LoRaJP.setSendIntervalMs(0) && fake::air);
    assert(LoRaJP.begin() && !fake::air && fake::erases == 1);
    const int commits = fake::commits;
    assert(LoRaJP.begin() && LoRaJP.setSendIntervalMs(60000));
    assert(!LoRaJP.sendIfReady("too early"));
    fake::us += minute;
    assert(LoRaJP.sendIfReady("no history writes"));
    assert(fake::commits == commits && fake::saves == 1);
    LoRaJP.setAirtimePersistence(true);
    assert(LoRaJP.begin() && LoRaJP.setSendIntervalMs(60000));
    fake::us += minute;
    assert(LoRaJP.sendIfReady("persist again") && fake::air);
    LoRaJP.setNvsWriteIntervalSec(0);
    assert(LoRaJP.begin() && !fake::air && fake::erases == 2);
    LoRaJP.setNvsWriteIntervalSec(-1);
    assert(!LoRaJP.begin());
  } else {
    // Keep polling for RX while the one-minute TX timer crosses millis() wrap.
    fake::now = UINT32_MAX - 1000;
    duplex::setup();
    duplex::loop();
    assert(!fake::writes && !fake::samples);
    fake::us += cold;
    duplex::loop();
    assert(fake::writes == 1);
    fake::us += minute;
    fake::now += 59999;
    duplex::loop();
    assert(fake::writes == 1);
    ++fake::now;
    duplex::loop();
    assert(fake::writes == 2);
  }
}
