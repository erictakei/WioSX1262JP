// ESP32-S3 deep sleep. Retain rolling usage and pause deadlines without flash.
#pragma once
#include "Profile.h"
#include <esp_attr.h>
#include <esp_system.h>
#include <soc/rtc.h>
#include <stddef.h>

namespace WioSX1262JP {
namespace detail {
constexpr uint64_t minuteUs = 60000000;
struct Timeline {
  struct Bucket {
    uint64_t minute;
    uint32_t used;
  };
  // Keep the oldest overlapping minute and a possible future timeout.
  static constexpr size_t slots = hourUs / minuteUs + 2;
  Bucket buckets[slots];
  uint64_t quietUntil, recoveryUntil, lastWrite;
  uint32_t recoveryUsed;
};

struct Snapshot {
  uint64_t station, timeUs, ticks;
  Timeline ledger;
};
struct WakeRecord {
  uint8_t image[sizeof(Snapshot)], inverse[sizeof(Snapshot)];
  uint32_t valid;
};
static RTC_DATA_ATTR volatile WakeRecord retained = {};
constexpr uint32_t wakeVersion = 0x574a5001;

inline void invalidateWake() { retained.valid = 0; }

inline void remember(uint64_t station, uint64_t now, const Timeline &ledger) {
  invalidateWake();
  if (rtc_clk_slow_src_get() != SOC_RTC_SLOW_CLK_SRC_RC_SLOW) return;
  const uint64_t ticks = rtc_time_get();
  if (!ticks) return;
  const Snapshot state{station, now, ticks, ledger};
  const auto *bytes = reinterpret_cast<const uint8_t *>(&state);
  for (size_t i = 0; i < sizeof(state); ++i) {
    retained.image[i] = bytes[i];
    retained.inverse[i] = uint8_t(~bytes[i]);
  }
  retained.valid = wakeVersion;  // Publish only the completed copy.
}

inline bool restore(uint64_t station, uint64_t &base, Timeline &ledger) {
  if (esp_reset_reason() != ESP_RST_DEEPSLEEP || retained.valid != wakeVersion ||
      rtc_clk_slow_src_get() != SOC_RTC_SLOW_CLK_SRC_RC_SLOW) return false;
  Snapshot state;
  auto *bytes = reinterpret_cast<uint8_t *>(&state);
  for (size_t i = 0; i < sizeof(state); ++i) {
    bytes[i] = retained.image[i];
    if (retained.inverse[i] != uint8_t(~bytes[i])) return false;
  }
  const uint64_t now = rtc_time_get();
  if (state.station != station || !state.ticks || now < state.ticks ||
      state.timeUs > INT64_MAX - 2 * hourUs) return false;
  // Discard a partial tick. Beyond two hours no prior charges can overlap.
  const uint64_t ticks = now == state.ticks ? 0 : now - state.ticks - 1;
  const uint64_t cap = 2 * hourUs;
  base = state.timeUs + (ticks > cap / rtcUsPerTick ? cap : ticks * rtcUsPerTick);
  ledger = state.ledger;
  return true;
}
}  // namespace detail
}  // namespace WioSX1262JP
