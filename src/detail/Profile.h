// Hardware defaults and policy constants shared by planning and enforcement.
#pragma once
#include <stdint.h>

namespace WioSX1262JP {
namespace detail {
// Manufacturer limits for the tested mode. See docs/japan-giteki.md.
namespace seeed {
struct Band {
  int32_t bandwidthKHz, firstKHz, lastKHz;
};
constexpr Band narrow{125, 920600, 928000};
constexpr Band wide{250, 920700, 927900};
constexpr int32_t maxPowerDbm = 10;
constexpr int32_t busyDbm = -80;
constexpr int32_t minSenseUs = 128;
constexpr uint32_t burstExclusiveUs = 400000;
constexpr uint32_t offExclusiveUs = 2000;
constexpr uint32_t budgetUs = 360000000;
}  // namespace seeed

// ARIB STD-T108 Part 2 adds unit-channel and timing combinations.
namespace arib {
constexpr int32_t unitKHz = 200;
constexpr int32_t longSenseUs = 5000;
constexpr uint32_t shortPairExclusiveUs = 200000;
constexpr uint32_t longPauseUs = 50000;
constexpr uint32_t extendedPauseAboveUs = 200000;
constexpr uint32_t extendedPauseFactor = 10;
}  // namespace arib

// Driver limits and engineering choices, independent of the supplier limits.
constexpr uint64_t hourUs = 3600000000ULL;
constexpr int32_t maxSenseUs = 20000;
constexpr uint32_t settleUs = 1500;
constexpr uint32_t maxGapUs = 500;
constexpr uint32_t maxAgeUs = 5000;  // Stale observation guard, independent of the ARIB dwell categories.
constexpr uint32_t txSetupUs = 5000;
constexpr uint32_t marginUs = 2000;
// With no RTC timing, the previous attempt could have needed the longest
// same-channel pause. Missing airtime history is handled separately.
constexpr uint32_t coldGuardUs = arib::extendedPauseFactor * seeed::burstExclusiveUs;
constexpr uint32_t rtcUsPerTick = 4;  // Credit using an upper clock estimate of 250 kHz.
// Storage granularity only. Never round the rolling ledger or a packet charge.
constexpr uint32_t nvsAirtimeStepUs = 1000000;
constexpr bool persistAirtime = false;  // Opt in to cold-start recovery.
constexpr int32_t nvsWriteIntervalSec = 300;  // Cooldown for downward corrections only.
constexpr int16_t inUse = -30001;  // No change attempted while another operation owns the radio.
constexpr int16_t badSettings = -30005;  // Invalid profile, ID or length.
constexpr int16_t unavailable = -30002;  // Missing or incompatible radio session.
constexpr int minPowerDbm = -9;
constexpr int32_t frequencyKHz = 923200;
constexpr int32_t dwellUs = 6000;
constexpr int32_t bandwidthKHz = seeed::narrow.bandwidthKHz;
static_assert(dwellUs >= seeed::minSenseUs && dwellUs <= maxSenseUs, "Invalid sensing default");
constexpr uint8_t sf = 7;
constexpr uint8_t codingRate = 5;  // 4/5
constexpr uint8_t syncWord = 0x12;
constexpr uint16_t preamble = 8;
constexpr int8_t initPowerDbm = 8;
constexpr float tcxoV = 1.8f;
}  // namespace detail
}  // namespace WioSX1262JP
