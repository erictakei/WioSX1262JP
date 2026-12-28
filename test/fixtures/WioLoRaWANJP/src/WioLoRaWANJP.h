// Offline consumer fixture. Only the completed LoRaWAN frame length crosses this boundary.
#pragma once
#include <WioSX1262JP.h>

namespace WioLoRaWANJP {
// Supply the effective radio settings and the entire PHYPayload, including the MIC.
// Use a signed length so invalid inputs reach the checker without narrowing to a byte.
inline WioSX1262JP::Report reviewUplink(WioSX1262JP::Settings radio, int32_t phyPayloadBytes) {
  radio.payloadBytes = phyPayloadBytes;
  return WioSX1262JP::checkFrame(radio);
}
// No W1 envelope or application period for a completed LoRaWAN uplink.
inline WioSX1262JP::Report planUplink(WioSX1262JP::Settings radio, size_t length) {
  return WioSX1262JP::planUplink(radio, length);
}
}  // namespace WioLoRaWANJP
