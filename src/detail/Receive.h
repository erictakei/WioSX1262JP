// Read one stopped RX buffer. The device owner latches any SPI or IRQ fault.
#pragma once
#include "../WioSX1262JP.h"
#include <RadioLib.h>

namespace WioSX1262JP {
namespace detail {
constexpr int16_t unexpectedIrq = -30004;

// Same header registers as RadioLib 7.7.1 getLoRaRxHeaderInfo. Its value-only
// register reads lose errors, so keep the bus result with each byte.
inline int16_t headerByte(Module &mod, uint16_t address, uint8_t &value) {
  const uint8_t cmd[] = {RADIOLIB_SX126X_CMD_READ_REGISTER,
                         uint8_t(address >> 8), uint8_t(address)};
  return mod.SPIreadStream(cmd, sizeof(cmd), &value, 1);
}

// Checked stream reads preserve the SPI errors lost by value-only getters.
// Freeze the packet while reading its IRQ, actual length, FIFO and metrics.
inline Result snapshot(Module &mod, int32_t codingRate, Frame &candidate) {
  uint8_t flags[2] = {};
  int16_t err = mod.SPIreadStream(RADIOLIB_SX126X_CMD_GET_IRQ_STATUS, flags, sizeof(flags));
  if (err) return {Event::fault, err};
  const uint16_t irq = (uint16_t(flags[0]) << 8) | flags[1];
  // Match RadioLib 7.7.1 readData. HeaderErr can belong to an earlier
  // packet. HeaderValid never overrides a payload CRC error.
  const bool badHeader = (irq & RADIOLIB_SX126X_IRQ_HEADER_ERR) &&
                         !(irq & RADIOLIB_SX126X_IRQ_HEADER_VALID);
  if ((irq & RADIOLIB_SX126X_IRQ_CRC_ERR) || badHeader) return {Event::rejected, 0};
  if (!(irq & RADIOLIB_SX126X_IRQ_RX_DONE) || (irq & RADIOLIB_SX126X_IRQ_TIMEOUT))
    return {Event::fault, unexpectedIrq};

  uint8_t info[2] = {};
  err = mod.SPIreadStream(RADIOLIB_SX126X_CMD_GET_RX_BUFFER_STATUS, info, sizeof(info));
  if (err) return {Event::fault, err};
  if (!info[0]) return {Event::rejected, 0};
  // Explicit LoRa headers can override the configured coding rate and CRC.
  uint8_t cr = 0, crc = 0;
  err = headerByte(mod, RADIOLIB_SX126X_REG_LORA_RX_CODING_RATE, cr);
  if (!err) err = headerByte(mod, RADIOLIB_SX126X_REG_FREQ_ERROR_RX_CRC, crc);
  if (err) return {Event::fault, err};
  if (!(crc & 0x10) || ((cr >> 4) & 7) != codingRate - 4)
    return {Event::rejected, 0};

  const uint8_t command[] = {RADIOLIB_SX126X_CMD_READ_BUFFER, info[1]};
  err = mod.SPIreadStream(command, sizeof(command), candidate.bytes, info[0]);
  if (err) return {Event::fault, err};
  candidate.length = info[0];

  uint8_t metrics[3] = {};
  err = mod.SPIreadStream(RADIOLIB_SX126X_CMD_GET_PACKET_STATUS, metrics, sizeof(metrics));
  if (err) return {Event::fault, err};
  // Match RadioLib 7.7.1 getRSSI() (signal RSSI) and signed quarter-dB SNR.
  candidate.rssiDbm = -0.5f * metrics[2];
  candidate.snrDb = 0.25f * (metrics[1] < 128 ? int(metrics[1]) : int(metrics[1]) - 256);
  candidate.metricsValid = metrics[2] != 0 && metrics[2] != 255;
  return {Event::received, 0};
}

}  // namespace detail
}  // namespace WioSX1262JP
