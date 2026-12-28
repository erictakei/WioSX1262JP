// Find the largest W1 application payload that fits a validated radio profile.
#pragma once
#include "../WioSX1262JP.h"

namespace WioSX1262JP {
namespace detail {
inline int32_t payloadLimit(const Settings &s, uint32_t availableUs) {
  // Fixed frames have exactly one candidate. For variable frames, airtime
  // increases in steps, so a failed size also rules out every larger size.
  const int32_t fixed = s.payloadBytes > int32_t(headerSize) ? s.payloadBytes - int32_t(headerSize) : 0;
  int32_t lo = s.payloadBytes ? fixed : 1;
  int32_t hi = s.payloadBytes ? fixed : int32_t(maxFrameSize - headerSize);
  int32_t best = 0;
  while (lo <= hi) {
    const int32_t n = lo + (hi - lo) / 2;
    const Report plan = checkPacket(s, n);
    if (plan.has(Level::error) || plan.has(Level::unsupported) || plan.reservedUs > availableUs) {
      hi = n - 1;
    } else {
      best = n;
      lo = n + 1;
    }
  }
  return best;
}
}  // namespace detail
}  // namespace WioSX1262JP
