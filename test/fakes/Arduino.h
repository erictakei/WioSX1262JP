// Native clock, GPIO and SPI fixture. There is no board connection.
#pragma once
#include <cassert>
#include <cstdint>
#define ESP_ARDUINO_VERSION_VAL(a,b,c) (((a)<<16)|((b)<<8)|(c))
#define ESP_ARDUINO_VERSION ESP_ARDUINO_VERSION_VAL(3,3,11)
constexpr int OUTPUT = 1, HIGH = 1, LOW = 0, SCK = 7, MISO = 8, MOSI = 9;
constexpr int MSBFIRST = 1, SPI_MODE0 = 0;
namespace fake {
inline uint32_t now = 0;
inline int gate = -1;
inline bool irq = false, busy = false;
inline void (*onIrqRead)() = nullptr;
inline bool spiOk = true;
}
inline uint32_t millis() { return fake::now; }
inline void pinMode(int pin, int mode) { assert(pin == 38 && mode == OUTPUT); }
inline void digitalWrite(int pin, int level) { assert(pin == 38); fake::gate = level; }
inline int digitalRead(int pin) {
  assert(pin == 39 || pin == 40);
  if (pin == 39 && fake::onIrqRead) fake::onIrqRead();
  return pin == 40 ? fake::busy : fake::irq;
}
struct SPISettings {
  SPISettings(int hz, int order, int mode) {
    assert(hz == 2000000 && order == MSBFIRST && mode == SPI_MODE0);
  }
};
struct Spi {
  bool begin(int sck, int miso, int mosi, int cs) {
    assert(sck == 7 && miso == 8 && mosi == 9 && cs == 41);
    return fake::spiOk;
  }
};
inline Spi SPI;
