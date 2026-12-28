// Internal B2B transaction. Hold the device guard from preflight through RX recovery.
#pragma once
#include "History.h"
#include "../WioSX1262JP.h"
#include <Arduino.h>
#include <RadioLib.h>
#include <esp_timer.h>
#include <string.h>

#if !defined(ARDUINO_XIAO_ESP32S3) || !defined(CONFIG_IDF_TARGET_ESP32S3)
#error "WioSX1262JP requires XIAO_ESP32S3"
#endif
#if ESP_ARDUINO_VERSION != ESP_ARDUINO_VERSION_VAL(3, 3, 11)
#error "WioSX1262JP requires Arduino-ESP32 3.3.11"
#endif
#if RADIOLIB_VERSION != 0x07070100 || !RADIOLIB_SPI_PARANOID
#error "WioSX1262JP requires RadioLib 7.7.1 with SPI checks enabled"
#endif
static_assert(SCK == 7 && MISO == 8 && MOSI == 9, "Unexpected B2B SPI pins");

namespace WioSX1262JP {
namespace detail {
constexpr int16_t badClock = -30006, badStorage = -30007, badRssi = -30008;
constexpr int16_t badTime = -30009, noDone = -30010, lateLaunch = -30011;
constexpr int rfSwitch = 38, dio1 = 39, busyPin = 40;

// NVS and sleep records use 64 bits. Zero is reserved for raw RX.
inline uint32_t wireStation(uint64_t saved) {
  const uint32_t low = uint32_t(saved);
  return low ? low : uint32_t(saved >> 32);
}

// Upper nibble identifies this format family. Lower nibble is the wire version.
// ID width is fixed, so neither the marker nor data contributes to those 32 bits.
constexpr uint8_t framingVersion = 1;
static_assert(framingVersion < 16, "The framing version occupies four bits");
constexpr uint8_t marker = 0xA0 | framingVersion;
static_assert(stationIdBytes == 4 && headerSize == 5, "Check W1 framing");

inline bool encode(Frame &wire, uint32_t id, const uint8_t *data, size_t n) {
  if (!id) return false;
  wire.bytes[0] = marker;
  for (size_t i = 0; i < stationIdBytes; ++i) wire.bytes[1 + i] = uint8_t(id >> (8 * i));
  memcpy(wire.bytes + headerSize, data, n);
  wire.length = n + headerSize;
  return true;
}

// A zero local station disables filtering. Network 0 itself is a real group.
inline bool decode(Frame &wire, uint32_t localStation = 0) {
  if (wire.length <= headerSize || wire.length > maxFrameSize || wire.bytes[0] != marker)
    return false;
  uint32_t id = 0;
  for (size_t i = 0; i < stationIdBytes; ++i) id |= uint32_t(wire.bytes[1 + i]) << (8 * i);
  if (!id || (localStation && networkId(id) != networkId(localStation))) return false;
  wire.station = id;
  wire.length -= headerSize;
  memmove(wire.bytes, wire.bytes + headerSize, wire.length);
  return true;
}

// Use a wider RX filter for energy detection. Nominal bandwidth alone cannot
// establish the sensitivity at the two edges. Measure it on the complete kit.
inline int16_t sense(Module &mod, SX1262 &radio, const Settings &s,
                     TxState &state, uint64_t &last, bool &clear) {
  int16_t err = radio.standby();
  if (!err) err = radio.setBandwidth(s.bandwidthKHz * 2);
  if (!err) err = radio.startReceive();
  if (err) return err;
  delayMicroseconds(settleUs);
  uint64_t first = 0;
  last = esp_timer_get_time();
  // Count from the first completed read, never from the request to enter RX.
  for (unsigned i = 0; i < 25000; ++i) {
    uint8_t raw = 0;
    err = mod.SPIreadStream(RADIOLIB_SX126X_CMD_GET_RSSI_INST, &raw, 1);
    if (err) return err;
    const uint64_t now = esp_timer_get_time();
    if (now <= last || now > INT64_MAX) return badClock;
    if (raw == 0 || raw == 255) return badRssi;
    // GetRssiInst is -raw/2 dBm. The caller cannot move the busy boundary.
    if (raw <= -2 * seeed::busyDbm || digitalRead(dio1)) {
      state = TxState::busy;
      return 0;
    }
    if (!i) first = now;
    const uint32_t gapLimit = uint32_t(s.senseUs) < maxGapUs ? uint32_t(s.senseUs) : maxGapUs;
    if (now - last > gapLimit || (s.senseUs < arib::longSenseUs &&
                                  now - first >= uint32_t(arib::longSenseUs))) {
      state = TxState::stale;
      return 0;
    }
    last = now;
    if (last - first >= uint32_t(s.senseUs)) {
      clear = true;
      return 0;
    }
  }
  return badClock;
}

inline int16_t awaitDone(Module &mod, uint64_t start, uint32_t reserved) {
  // DIO1 is mapped to TxDone. A missing interrupt never implies success.
  for (unsigned i = 0; i < 500; ++i) {
    const uint64_t now = esp_timer_get_time();
    if (now < start || now > INT64_MAX) return badClock;
    if (now - start > reserved) return noDone;
    if (digitalRead(dio1)) {
      uint8_t flags[2] = {};
      const int16_t err = mod.SPIreadStream(RADIOLIB_SX126X_CMD_GET_IRQ_STATUS, flags, 2);
      if (err) return err;
      return ((uint16_t(flags[0]) << 8) | flags[1]) == RADIOLIB_SX126X_IRQ_TX_DONE
          ? 0 : noDone;
    }
    delay(1);
  }
  return noDone;
}

}  // namespace detail
}  // namespace WioSX1262JP
