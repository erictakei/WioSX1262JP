// Mock the checked radio bus and record stage and SetTx commands. Reject unexpected SPI operations.
#pragma once
#include "Arduino.h"
#include <cstddef>
#include <cstring>
#include <WioSX1262JP.h>
#include <esp_timer.h>
#include <nvs.h>
constexpr int RADIOLIB_SX126X_CMD_GET_RSSI_INST = 0x15, RADIOLIB_SX126X_CMD_SET_TX = 0x83;
constexpr int RADIOLIB_SX126X_STANDBY_XOSC = 1;
constexpr int RADIOLIB_RADIO_MODE_TX = 2, RADIOLIB_SX126X_IRQ_TX_DONE = 1;
struct RadioModeConfig_t {
  struct { const uint8_t *data; size_t len; uint8_t addr; } transmit;
};
#define RADIOLIB_VERSION 0x07070100
#define RADIOLIB_SPI_PARANOID 1
constexpr int RADIOLIB_SX126X_IRQ_HEADER_VALID = 16;
constexpr int RADIOLIB_SX126X_IRQ_CRC_ERR = 64, RADIOLIB_SX126X_IRQ_HEADER_ERR = 32;
constexpr int RADIOLIB_SX126X_IRQ_RX_DONE = 2, RADIOLIB_SX126X_IRQ_TIMEOUT = 512;
constexpr int RADIOLIB_SX126X_IRQ_ALL = 0x43ff;
constexpr int RADIOLIB_SX126X_CMD_READ_BUFFER = 0x1e, RADIOLIB_SX126X_CMD_GET_IRQ_STATUS = 0x12;
constexpr int RADIOLIB_SX126X_CMD_GET_RX_BUFFER_STATUS = 0x13;
constexpr int RADIOLIB_SX126X_CMD_GET_PACKET_STATUS = 0x14;
constexpr int RADIOLIB_SX126X_LORA_CR_4_5 = 1;
constexpr int RADIOLIB_SX126X_CMD_READ_REGISTER = 0x1d;
constexpr int RADIOLIB_SX126X_REG_LORA_RX_CODING_RATE = 0x0749;
constexpr int RADIOLIB_SX126X_REG_FREQ_ERROR_RX_CRC = 0x076b;
namespace fake {
inline WioSX1262JP::Settings expected;
inline uint16_t flags = 2, txFlags = 1;
inline int width = 125, samples = 0, gap = 50, stageDelay = 1000;
inline uint8_t rssi = 200, wire[255] = {};
inline bool echo = false, done = true;
inline unsigned writes = 0, ticks = 0;
inline bool warmStandby = false;
inline size_t wireSize = 0;
inline void (*duringTx)() = nullptr;
inline uint8_t length = 20, rate = 1, signal = 175;
inline bool crc = true;
inline int fail = 0, starts = 0, inits = 0;
inline int retunes = 0;
inline float tunedMHz = 0;
inline bool listening = false;
inline void (*duringBegin)() = nullptr;
}
struct Module {
  Module(int cs, int dio, int reset, int busy, Spi &, SPISettings) {
    assert(cs == 41 && dio == 39 && reset == 42 && busy == 40);
  }
  int16_t SPIreadStream(int cmd, uint8_t *bytes, size_t length) {
    switch (cmd) {
      case 0x15:
        assert(length == 1 && fake::gate == HIGH);
        assert(fake::width == fake::expected.bandwidthKHz * 2);
        ++fake::samples;
        fake::us += fake::gap;
        bytes[0] = fake::rssi;
        break;
      case 0x12:
        assert(length == 2);
        bytes[0] = fake::flags >> 8;
        bytes[1] = fake::flags & 255;
        break;
      case 0x13:
        assert(length == 2);
        bytes[0] = fake::length;
        bytes[1] = 17;
        break;
      case 0x14:
        assert(length == 3);
        bytes[1] = 245;
        bytes[2] = fake::signal;
        break;
      default: assert(false);
    }
    return fake::fail == cmd ? -77 : 0;
  }
  int16_t SPIwriteStream(int cmd, const uint8_t *p, size_t n, bool wait, bool verify) {
    assert(cmd == 0x83 && n == 3 && !wait && !verify && fake::gate == LOW);
    assert(fake::width == fake::expected.bandwidthKHz && fake::written && !fake::irq);
    ++fake::writes;
    fake::ticks = (unsigned(p[0]) << 16) | (unsigned(p[1]) << 8) | p[2];
    assert(fake::ticks > 0 && fake::ticks < 25600);
    if (fake::duringTx) fake::duringTx();
    // Simulate airtime after SPI returns and before observing TxDone.
    fake::onIrqRead = [] {
      fake::us += WioSX1262JP::checkPacket(fake::expected, fake::wireSize - WioSX1262JP::headerSize).airtimeUs;
      fake::irq = fake::done;
      fake::flags = fake::txFlags;
      fake::onIrqRead = nullptr;
    };
    return fake::fail == cmd ? -77 : 0;
  }
  int16_t SPIreadStream(const uint8_t *cmd, size_t count, uint8_t *bytes, size_t length) {
    if (cmd[0] == 0x1d) {
      assert(count == 3 && length == 1 && cmd[1] == 7);
      assert(cmd[2] == 0x49 || cmd[2] == 0x6b);
      *bytes = (cmd[2] == 0x49 ? fake::rate : uint8_t(fake::crc)) << 4;
      return fake::fail == cmd[2] ? -77 : 0;
    }
    assert(count == 2 && cmd[0] == 0x1e && cmd[1] == 17 && length == fake::length);
    for (size_t i = 0; i < length; ++i) bytes[i] = fake::echo ? fake::wire[i] : uint8_t(i + 1);
    return fake::fail == cmd[0] ? -77 : 0;
  }
};
struct ConfigLoRa_t {
  float frequency, bandwidth;
  int spreadingFactor, codingRate, syncWord, power, preambleLength;
};
struct SX1262 {
  float tcxoVoltage = 0;
  explicit SX1262(Module *) {}
  int16_t begin(const ConfigLoRa_t &c) {
    ++fake::inits;
    const auto &s = fake::expected;
    assert(c.frequency == s.frequencyKHz / 1000.0f && c.bandwidth == s.bandwidthKHz);
    assert(c.spreadingFactor == s.sf && c.codingRate == s.codingRate && c.syncWord == 0x12);
    assert(c.power == s.powerDbm && c.preambleLength == s.preamble);
    fake::tunedMHz = c.frequency;
    fake::width = c.bandwidth;
    fake::irq = false;
    assert(tcxoVoltage == 1.8f && fake::gate == LOW);
    if (fake::duringBegin) fake::duringBegin();
    return fake::fail == 1 ? -77 : setOutputPower(int8_t(c.power));
  }
  virtual int16_t setOutputPower(int8_t) { assert(false); return -1; }
  int16_t setOutputPower(int power, bool optimize) {
    assert(!optimize && power == fake::expected.powerDbm && power <= 10);
    return fake::fail == 7 ? -77 : 0;
  }
  int16_t setFrequency(float mhz) {
    assert(!fake::listening);
    ++fake::retunes;
    if (fake::fail == 12) return -77;
    fake::tunedMHz = mhz;
    return 0;
  }
  int16_t setBandwidth(int bw) {
    fake::width = bw;
    return fake::fail == 8 ? -77 : 0;
  }
  unsigned getTimeOnAir(size_t len) {
    return WioSX1262JP::checkPacket(fake::expected, len - WioSX1262JP::headerSize).airtimeUs + (fake::fail == 9);
  }
  int16_t stageMode(int mode, RadioModeConfig_t *cfg) {
    assert(fake::warmStandby);
    assert(mode == RADIOLIB_RADIO_MODE_TX && fake::gate == HIGH);
    assert(fake::width == fake::expected.bandwidthKHz && cfg->transmit.len <= 255);
    fake::wireSize = cfg->transmit.len;
    memcpy(fake::wire, cfg->transmit.data, fake::wireSize);
    fake::us += fake::stageDelay;
    return fake::fail == 10 ? -77 : 0;
  }
  int16_t explicitHeader() { return 0; }
  int16_t setCRC(int len) { assert(len == 2); return 0; }
  int16_t sleep(bool warm) { assert(warm && fake::gate == LOW); return fake::fail == 2 ? -77 : 0; }
  int16_t startReceive() {
    assert(fake::gate == HIGH);
    ++fake::starts;
    fake::listening = fake::fail != 3;
    return fake::fail == 3 ? -77 : 0;
  }
  int16_t standby() {
    fake::listening = false;
    fake::onIrqRead = nullptr;
    fake::warmStandby = false;
    return fake::fail == 4 ? -77 : 0;
  }
  int16_t standby(uint8_t mode, bool wakeup) {
    assert(mode == RADIOLIB_SX126X_STANDBY_XOSC && !wakeup);
    fake::warmStandby = true;
    return fake::fail == 11 ? -77 : 0;
  }
  int16_t clearIrqFlags(int flags) {
    assert(flags == RADIOLIB_SX126X_IRQ_ALL);
    fake::irq = false;
    return fake::fail == 6 ? -77 : 0;
  }
};
