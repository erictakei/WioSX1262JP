// Map ARIB unit numbers to the certified frequency grids. Let checkPacket
// decide which entries are usable with the current sensing and timing profile.
#pragma once
#include "../Settings.h"

namespace WioSX1262JP {
namespace detail {
// ARIB STD-T108 Part 2, Table 3-11. A two-unit pair starts on its lower unit.
constexpr int32_t firstUnit = 24;

inline int32_t channelKHz(int64_t channel, int32_t bandwidthKHz) {
  const auto &band = bandwidthKHz == seeed::wide.bandwidthKHz ? seeed::wide : seeed::narrow;
  const int32_t last = firstUnit + (band.lastKHz - band.firstKHz) / arib::unitKHz;
  // Reject oversized input before multiplication or conversion to a smaller type.
  if (channel < firstUnit || channel > last) return 0;
  return band.firstKHz + (int32_t(channel) - firstUnit) * arib::unitKHz;
}

// Called with a validated center, zero for no selection, or a signed error.
// The midpoint of two units rounds down to the lower channel number.
inline int32_t channelNumber(int32_t kHz) {
  return kHz <= 0 ? kHz : firstUnit + (kHz - seeed::narrow.firstKHz) / arib::unitKHz;
}

inline bool validRadioProfile(const Settings &s) {
  const size_t n = s.payloadBytes == 0 ? 1 : s.payloadBytes > int32_t(headerSize)
      ? size_t(s.payloadBytes) - headerSize : 0;
  const Report plan = checkPacket(s, n);
  return !plan.has(Level::error) && !plan.has(Level::unsupported);
}
}  // namespace detail
}  // namespace WioSX1262JP
