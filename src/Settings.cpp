// Shared frame screening and periodic direct LoRa checks. See docs/japan-giteki.md.
#include "WioSX1262JP.h"
#include "detail/Profile.h"

namespace WioSX1262JP {
namespace {
namespace seeed = detail::seeed;
namespace arib = detail::arib;
struct Finding {
  Level level;
  const char *code;
  const char *text;
};
constexpr Finding findings[] = {
  {Level::error, "bandwidth", "Choose 125 or 250 kHz from the certificate."},
  {Level::error, "frequency", "Center must be on the 200 kHz grid for the selected bandwidth."},
  {Level::error, "power", "Rated output exceeds 10 dBm (10 mW). Reduce the requested power."},
  {Level::error, "senseDuration", "Seeed specifies at least 128 us of carrier sensing."},
  {Level::error, "senseWidth", "Effective sensing must cover exactly 200 kHz per unit channel."},
  {Level::error, "threshold", "Seeed specifies exactly -80 dBm. Verify the threshold at the antenna input."},
  {Level::error, "channelMode", "Short dwell needs units 33-61. Long dwell needs units 24-38."},
  {Level::error, "groupBoundary", "Do not combine unit channels 32 and 33."},
  {Level::error, "length", "Specify 1-255 payload bytes including framing."},
  {Level::error, "period", "Specify a positive start-to-start period in ms."},
  {Level::error, "burst", "Burst must be under 400 ms and under 200 ms for short two-unit sensing."},
  {Level::error, "pause", "Increase the period to include the burst and its required silence."},
  {Level::error, "hourly", "Periodic airtime exceeds the conservative 360 s per rolling hour."},
  {Level::unsupported, "modulation", "Estimator supports SF7-12, CR 4/5-4/8, preamble 8-65535."},
  {Level::unsupported, "radioPower", "Requested power is below the supported SX1262 range."},
  {Level::unsupported, "dwellRange", "This driver supports sensing windows up to 20000 us."},
  {Level::error, "frameSize", "Include the 5-byte W1 header and match the actual payload length."},
  {Level::error, "buffer", "Supply a non-null data buffer."},
  {Level::verify, "antenna", "Check module marking, antenna part, feed, gain and EIRP."},
  {Level::verify, "host", "Confirm host scope, station ID and peer matching requirements, timing mode and RF switch."},
  {Level::verify, "detection", "Verify coverage and detection at the antenna including non-LoRa signals."},
  {Level::verify, "measuredEmission", "Verify physical output, bandwidth, emissions and timing under faults."},
  {Level::verify, "schedule", "Check actual pauses and rolling airtime across all attempts and channels."},
  {Level::error, "storageInterval", "Use a nonnegative NVS interval in seconds. Zero clears saved airtime."}
};
constexpr size_t count = static_cast<size_t>(Issue::count);
static_assert(count <= 32 && count == sizeof(findings) / sizeof(findings[0]), "Issue table mismatch");

void add(Report &report, Issue issue) {
  report.findings |= uint32_t(1) << static_cast<unsigned>(issue);
}

// Explicit header, payload CRC, normal interleaver. Match RadioLib auto LDRO.
// Up to 65535 preamble symbols at SF12/BW125 fits in uint32_t microseconds.
uint32_t estimate(const Settings &s) {
  const uint32_t symbolUs = (1000u << s.sf) / s.bandwidthKHz;
  const uint32_t divisor = 4 * (s.sf - (symbolUs >= 16000 ? 2 : 0));
  const int bits = 8 * s.payloadBytes + 16 + 28 - 4 * s.sf;
  const uint32_t groups = bits > 0 ? (bits + divisor - 1) / divisor : 0;
  const uint32_t symbols = s.preamble + 8 + groups * s.codingRate;
  return (4 * symbols + 17) * (symbolUs / 4);
}

void checkBurst(const Settings &s, Report &r, bool shortDwell) {
  const uint32_t air = r.reservedUs ? r.reservedUs : r.airtimeUs;
  const bool two = s.bandwidthKHz == seeed::wide.bandwidthKHz;
  // Always apply Seeed's tested-mode limits. ARIB can require tighter bounds.
  if (air >= seeed::burstExclusiveUs ||
      (shortDwell && two && air >= arib::shortPairExclusiveUs)) add(r, Issue::burst);
  if (s.senseUs < seeed::minSenseUs) return;
  // Recompute both values when the hardware reservation replaces ideal airtime.
  r.requiredPauseUs = seeed::offExclusiveUs + 1;
  if (!shortDwell && r.requiredPauseUs < arib::longPauseUs) r.requiredPauseUs = arib::longPauseUs;
  // Reject oversized bursts above before multiplying a potentially huge estimate.
  const uint32_t tenfold = air < seeed::burstExclusiveUs ? arib::extendedPauseFactor * air : 0;
  if (shortDwell && !two && air > arib::extendedPauseAboveUs && tenfold > r.requiredPauseUs)
    r.requiredPauseUs = tenfold;
  r.minPauseUs = s.tenfoldPause && tenfold > r.requiredPauseUs ? tenfold : r.requiredPauseUs;
}

void checkPeriod(const Settings &s, Report &r) {
  if (s.periodMs <= 0) {
    add(r, Issue::period);
    return;
  }
  const uint32_t air = r.reservedUs ? r.reservedUs : r.airtimeUs;
  if (!air) return;

  const uint64_t period = uint64_t(s.periodMs) * 1000;
  if (period < uint64_t(air) + r.minPauseUs) add(r, Issue::pause);
  if (period < air) return;  // Overlapping bursts cannot be scheduled.
  constexpr uint64_t hourUs = detail::hourUs;
  // A sliding hour contains complete periods and at most one partial burst.
  const uint64_t remainder = hourUs % period;
  r.hourlyUs = (hourUs / period) * air + (remainder < air ? remainder : air);
  if (r.hourlyUs > seeed::budgetUs) add(r, Issue::hourly);
}
}  // namespace

bool Report::has(Issue issue) const {
  const auto i = static_cast<unsigned>(issue);
  return i < count && (findings & (uint32_t(1) << i));
}

bool Report::has(Level severity) const {
  for (size_t i = 0; i < count; ++i)
    if (has(Issue(i)) && level(Issue(i)) == severity) return true;
  return false;
}

Level level(Issue issue) {
  const auto i = static_cast<unsigned>(issue);
  return i < count ? findings[i].level : Level::error;
}

const char *message(Issue issue) {
  const auto i = static_cast<unsigned>(issue);
  return i < count ? findings[i].text : "Unknown issue";
}

const char *code(Issue issue) {
  const auto i = static_cast<unsigned>(issue);
  return i < count ? findings[i].code : "unknown";
}

uint32_t timeOnAirUs(size_t length) {
  if (length == 0 || length > maxFrameSize) return 0;
  Settings s;
  s.payloadBytes = int32_t(length);
  return estimate(s);
}

namespace {
// Both entry points use this one set of hardware, sensing and burst checks.
Report screenFrame(const Settings &s) {
  Report r;
  const bool two = s.bandwidthKHz == seeed::wide.bandwidthKHz;
  const bool widthOk = two || s.bandwidthKHz == seeed::narrow.bandwidthKHz;
  const bool shortDwell = s.senseUs < arib::longSenseUs;
  if (!widthOk) add(r, Issue::bandwidth);
  if (s.nvsWriteIntervalSec < 0) add(r, Issue::storageInterval);
  if (s.powerDbm > seeed::maxPowerDbm) add(r, Issue::power);
  if (s.powerDbm < detail::minPowerDbm) add(r, Issue::radioPower);
  if (s.senseUs < seeed::minSenseUs) add(r, Issue::senseDuration);
  if (s.senseUs > detail::maxSenseUs) add(r, Issue::dwellRange);
  if (s.busyDbm != seeed::busyDbm) add(r, Issue::threshold);
  if (widthOk) {
    const auto &band = two ? seeed::wide : seeed::narrow;
    const int halfSpan = two ? arib::unitKHz / 2 : 0;
    if (s.frequencyKHz < band.firstKHz || s.frequencyKHz > band.lastKHz ||
        (s.frequencyKHz - band.firstKHz) % arib::unitKHz) {
      add(r, Issue::frequency);
    } else {
      if (two && s.frequencyKHz == 922300) add(r, Issue::groupBoundary);
      if (shortDwell ? s.frequencyKHz - halfSpan < 922400 : s.frequencyKHz + halfSpan > 923400)
        add(r, Issue::channelMode);
    }
    if (s.senseWidthKHz != arib::unitKHz * (two ? 2 : 1)) add(r, Issue::senseWidth);
  }
  if (s.payloadBytes <= 0 || s.payloadBytes > int32_t(maxFrameSize)) add(r, Issue::length);
  if (s.sf < 7 || s.sf > 12 || s.codingRate < 5 || s.codingRate > 8 ||
      s.preamble < 8 || s.preamble > 65535) add(r, Issue::modulation);
  if (widthOk && !r.has(Issue::length) && !r.has(Issue::modulation)) {
    r.airtimeUs = estimate(s);
    checkBurst(s, r, shortDwell);
  }
  // No caller-supplied assertion can clear hardware and scope verification.
  add(r, Issue::antenna);
  add(r, Issue::host);
  add(r, Issue::detection);
  add(r, Issue::measuredEmission);
  return r;
}
}  // namespace

Report checkFrame(const Settings &s) {
  Report r = screenFrame(s);
  add(r, Issue::schedule);
  return r;
}

Report check(const Settings &s) {
  Report r = screenFrame(s);
  checkPeriod(s, r);
  return r;
}

Report planUplink(const Settings &s) {
  Report r = checkFrame(s);
  if (r.has(Level::error) || r.has(Level::unsupported)) return r;
  // SetTx(0) disables the chip timeout. Round up to the next 1/64 ms tick.
  r.timeoutTicks = ((r.airtimeUs + detail::txSetupUs) * 64 + 999) / 1000;
  r.reservedUs = (r.timeoutTicks * 1000 + 63) / 64 + detail::marginUs;
  checkBurst(s, r, s.senseUs < arib::longSenseUs);
  return r;
}

Report planUplink(Settings s, size_t phyBytes) {
  s.payloadBytes = phyBytes <= maxFrameSize ? int32_t(phyBytes) : 0;
  return planUplink(s);
}

Report checkPacket(const Settings &s, size_t length) {
  Settings effective = s;
  effective.payloadBytes = length && length <= maxFrameSize - headerSize
      ? int32_t(length + headerSize) : 0;
  Report r = planUplink(effective);
  if (!effective.payloadBytes || (s.payloadBytes && s.payloadBytes != effective.payloadBytes))
    add(r, Issue::frameSize);
  // Only a periodic sender promises to repeat this packet. The radio still
  // checks the required pause and rolling usage on every on-demand request.
  if (effective.periodMs != 0) checkPeriod(effective, r);
  return r;
}
}  // namespace WioSX1262JP
