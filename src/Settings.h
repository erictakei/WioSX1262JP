// Shared Japanese PHY limits, conservative radio plan and P2P sizing.
#pragma once
#include "detail/Profile.h"
#include <stddef.h>
#include <stdint.h>

namespace WioSX1262JP {
// Whole units avoid floating point rounding onto a different channel.
struct Settings {
  int32_t frequencyKHz = detail::frequencyKHz;
  int32_t bandwidthKHz = detail::bandwidthKHz;
  int32_t powerDbm = detail::initPowerDbm;
  int32_t sf = detail::sf;
  int32_t codingRate = detail::codingRate;  // Denominator, e.g. 5 for 4/5.
  int32_t preamble = detail::preamble;
  int32_t payloadBytes = 0;  // Full PHY payload. Zero selects variable length in Radio.
  int32_t senseUs = detail::dwellUs;
  int32_t senseWidthKHz = detail::arib::unitKHz;  // Required effective coverage, not a filter setting.
  int32_t busyDbm = detail::seeed::busyDbm;  // Checked for equality. No threshold override.
  int32_t periodMs = 30000;  // Start to start. Zero selects on-demand P2P.
  int32_t nvsWriteIntervalSec = detail::nvsWriteIntervalSec;  // Correction cooldown. Zero disables saving.
  bool persistAirtime = detail::persistAirtime;  // The automatic ID always stays in NVS.
  bool tenfoldPause = false;  // Optionally extend silence after every charged attempt.
};

// Snapshot before a packet is charged. An incomplete hour omits unknown usage
// from before a reset. Never treat that headroom as proof of compliance.
struct AirtimeStatus {
  uint32_t remainingUs = 0;
  bool historyComplete = false;
};

// A manual save succeeds if flash already matches the ledger or was updated.
enum class AirtimeSave : uint8_t {
  saved, unchanged, disabled, incomplete, busy, unavailable, clockError, storageError
};

enum class Level : uint8_t { error, unsupported, verify };
enum class Issue : uint8_t {
  bandwidth, frequency, power, senseDuration, senseWidth, threshold, channelMode,
  groupBoundary, length, period, burst, pause, hourly,
  modulation, radioPower, dwellRange, frameSize, buffer,
  antenna, host, detection, measuredEmission, schedule, storageInterval, count
};

struct Report {
  uint32_t findings = 0;
  uint32_t airtimeUs = 0;      // Zero if the packet estimate is unavailable.
  uint32_t timeoutTicks = 0;   // Nonzero SX1262 timeout in 15.625 us units for hardware.
  uint32_t reservedUs = 0;     // Rounded timeout plus additional margin.
  uint32_t minPauseUs = 0;     // Effective silence, including any optional extension.
  uint64_t hourlyUs = 0;       // Ideal periodic maximum. Zero if unavailable.
  uint32_t requiredPauseUs = 0;  // Minimum before applying the optional tenfold pause.
  bool has(Issue issue) const;
  bool has(Level level) const;
};

// One complete PHY payload. No period, traffic history or P2P simulation limits.
// Always reports schedule verification. Never authorizes a transmission.
Report checkFrame(const Settings &settings);

// Direct LoRa only. Add the periodic schedule for an ideal frame.
Report check(const Settings &settings);
// Both paths below use the same radio constraints. No API accepts a report as authority.
Report planUplink(const Settings &settings);  // Full PHY payload, no periodic assumption.
Report planUplink(Settings settings, size_t phyBytes);  // Recompute from a constructed buffer.
// The entire 32-bit ID is independent of the format byte and application data.
constexpr size_t stationIdBytes = sizeof(uint32_t);
constexpr size_t headerSize = 1 + stationIdBytes;
Report checkPacket(const Settings &settings, size_t applicationBytes);
Level level(Issue issue);
const char *message(Issue issue);
const char *code(Issue issue);
}  // namespace WioSX1262JP
