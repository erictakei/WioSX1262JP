// Run the non-transmitting Arduino sketches with a simulated clock, receiver and Serial Monitor.
#include <RadioLib.h>
#include <WioLoRaWANJP.h>
#include <cstdarg>
#include <cstdio>
#include <string>

struct {
  int key = -1;
  std::string text;
  void begin(int baud) { assert(baud == 115200); }
  int read() {
    int result = key;
    key = -1;
    return result;
  }
  void print(const char *s) { text += s; }
  void println(unsigned long n) { println(std::to_string(n).c_str()); }
  void println(const char *s = "") { text += s; text += '\n'; }
  void printf(const char *format, ...) {
    char buffer[256];
    va_list args;
    va_start(args, format);
    vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);
    text += buffer;
  }
} Serial;

// The mock radio advances only its microsecond clock. These two sketches also use millis().
namespace simulation {
void delay(uint32_t ms) {
  ::delay(ms);
  fake::now += ms;
}
#include "../examples/Bench/Bench.ino"
}
namespace binary {
using simulation::delay;
uint8_t lowByte(uint16_t value) { return uint8_t(value); }
uint8_t highByte(uint16_t value) { return uint8_t(value >> 8); }
uint16_t word(uint8_t high, uint8_t low) { return (uint16_t(high) << 8) | low; }
#include "../examples/SensorLoopback/SensorLoopback.ino"
}
namespace power {
#include "../examples/CheckSettings/CheckSettings.ino"
}
namespace channels {
#include "../examples/ChannelSelect/ChannelSelect.ino"
}
namespace listener {
#include "../examples/ReceiveOnly/ReceiveOnly.ino"
}
namespace adapter {
#include "fixtures/WioLoRaWANJP/examples/ReviewUplink/ReviewUplink.ino"
}

static void offline() {
  simulation::setup();
  simulation::loop();
  assert(fake::now == 30000 && Serial.text.find("Estimated airtime in microseconds: " + std::to_string(WioSX1262JP::timeOnAirUs(15))) != std::string::npos);
  binary::setup();
  binary::loop();
  assert(fake::now == 60000 && Serial.text.find("Sensor 7: 23.5 C, 3810 mV") != std::string::npos);
  Serial.text.clear();
  power::setup();
  power::loop();
  assert(Serial.text.find("8 dBm") < Serial.text.find("14 dBm"));
  assert(Serial.text.find("14 dBm") < Serial.text.find("ERROR [power]"));
  assert(Serial.text.find("ERROR [power]") != std::string::npos);
  adapter::setup();
  assert(Serial.text.find("71936 microseconds") != std::string::npos);
  assert(!fake::inits);
}

static void selectChannel() {
  channels::setup();
  assert(LoRaJP.getChannel() == 37);
  Serial.key = '2';
  channels::loop();
  assert(LoRaJP.getChannel() == 38 && Serial.text.find("923400 kHz") != std::string::npos);
  Serial.key = '\n';
  channels::loop();
  assert(fake::retunes == 1);
  Serial.key = '1';
  channels::loop();
  assert(LoRaJP.getChannel() == 37);
  fake::fail = 12;
  Serial.key = '2';
  channels::loop();
  assert(!channels::listening);
}

static void listen() {
  listener::setup();
  fake::fail = 1;
  listener::loop();
  assert(!listener::listening && fake::us >= 5000000);
  fake::fail = 0;
  listener::loop();
  assert(listener::listening);
  fake::irq = true;
  listener::loop();
  assert(Serial.text.find("Received 20 bytes\nRSSI -87.5 dBm, SNR -2.75 dB") != std::string::npos);
  fake::fail = RADIOLIB_SX126X_CMD_GET_IRQ_STATUS;
  fake::irq = true;
  listener::loop();
  assert(!listener::listening);
  fake::fail = 0;
  listener::loop();
  assert(listener::listening);
}

int main(int argc, char **argv) {
  if (argc == 1) offline();
  else if (!strcmp(argv[1], "channel")) selectChannel();
  else if (!strcmp(argv[1], "listener")) listen();
  else assert(false);
  assert(!fake::writes && !fake::samples);
}
