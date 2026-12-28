// One rolling airtime ledger across channels, station IDs and reconfiguration.
#pragma once
#include "Storage.h"
#include "../Settings.h"
#include <esp_timer.h>

namespace WioSX1262JP {
namespace detail {
class History {
  Storage storage_;
  Timeline ledger_ = {};
  uint64_t origin_ = 0, base_ = 0, last_ = 0, next_ = 0;
  uint32_t prior_ = 0;
  uint32_t correctionSec_ = 0;
  bool loaded_ = false, failed_ = false;

  uint64_t logical(uint64_t local) const { return base_ + (local - origin_); }

  bool validTime(uint64_t now) const {
    return now >= last_ && now <= uint64_t(INT64_MAX) - base_;
  }

  bool validCost(uint32_t cost) const {
    return loaded_ && cost && cost < seeed::burstExclusiveUs;
  }

  static constexpr uint64_t windowMinutes = hourUs / minuteUs;
  static uint64_t oldestMinute(uint64_t now) {
    const uint64_t current = now / minuteUs;
    return current > windowMinutes ? current - windowMinutes : 0;
  }

  static uint32_t remaining(uint64_t used) {
    return used < seeed::budgetUs ? uint32_t(seeed::budgetUs - used) : 0;
  }

  uint64_t usage(uint64_t now) const {
    const uint64_t oldest = oldestMinute(now);
    uint64_t used = now < ledger_.recoveryUntil ? ledger_.recoveryUsed : 0;
    for (const auto &bucket : ledger_.buckets) {
      if (bucket.minute >= oldest) used += bucket.used;
    }
    return used;
  }

  bool covered(uint64_t now) const {
    return ledger_.recoveryUsed || now >= ledger_.recoveryUntil;
  }

  // The radio period uses local time. Pause and recovery survive deep sleep.
  uint64_t earliestStart(uint64_t now, uint64_t t) const {
    uint64_t start = t;
    if (next_ > now) start += next_ - now;
    if (start < ledger_.quietUntil) start = ledger_.quietUntil;
    if (correctionSec_ && !covered(start)) start = ledger_.recoveryUntil;
    return start;
  }

  bool store(uint64_t now, uint32_t amount) {
    if (!storage_.reserve(amount)) return false;
    ledger_.lastWrite = now;
    return true;
  }

  bool cover(uint64_t now, uint64_t used, uint32_t cost) {
    if (!correctionSec_) return true;  // RAM and RTC only.
    const uint64_t required = used + cost;  // Already checked against the budget.
    const uint64_t step = nvsAirtimeStepUs;
    const uint64_t rounded = ((required + step - 1) / step) * step;
    const uint32_t saved = storage_.saved();
    if (saved >= required) {
      // Avoid rewriting flash every time usage oscillates across a step.
      // Correct a stale peak on the next request after a substantial drop.
      if (saved <= rounded || (used && saved < rounded + 2 * step) ||
          now - ledger_.lastWrite < uint64_t(correctionSec_) * 1000000) return true;
    }
    // A cold restart already counted all saved headroom as used. Adding a
    // whole step per single-packet boot can exhaust the budget prematurely.
    const bool firstAfterReset = now < ledger_.recoveryUntil && ledger_.recoveryUsed &&
                                 used == ledger_.recoveryUsed;
    const uint64_t target = firstAfterReset ? required : rounded;
    const uint32_t ceiling = target < seeed::budgetUs ? uint32_t(target) : seeed::budgetUs;
    return store(now, ceiling);
  }

 public:
  // Load the identity even in RAM + RTC mode. Clear stale flash history
  // before a possible TX so a later cold boot cannot reuse an old bound.
  bool loadStation(int32_t seconds) {
    if (seconds < 0 || !storage_.load(seconds == 0, prior_)) return false;
    correctionSec_ = uint32_t(seconds);
    return true;
  }

  bool begin() {
    if (!station() || !clockOk(esp_timer_get_time())) return false;
    if (loaded_) return true;
    // The radio is now stopped. No wall time is trusted on a cold boot.
    if (!restore(station(), base_, ledger_)) {
      ledger_.quietUntil = coldGuardUs;
      // A saved zero proves a covered idle hour. Absence proves nothing.
      ledger_.recoveryUntil = storage_.hasSaved() && !prior_ ? 0 : hourUs;
      ledger_.recoveryUsed = prior_;
    }
    // Sample local time after the RTC to avoid double-counting elapsed time.
    origin_ = esp_timer_get_time();
    if (!clockOk(origin_)) return false;
    remember(station(), base_, ledger_);
    loaded_ = true;
    return true;
  }

  uint64_t station() const { return storage_.station(); }
  bool clockOk(uint64_t now) {
    if (!validTime(now)) {
      invalidateWake();
      failed_ = true;
    }
    last_ = now;
    return !failed_;
  }

  // The caller holds the radio guard. Never lower a bound during a possible
  // launch, nor turn missing pre-reset usage into a trusted zero.
  AirtimeSave save(uint64_t now) {
    if (!loaded_) return AirtimeSave::unavailable;
    if (!correctionSec_) return AirtimeSave::disabled;
    if (!clockOk(now)) return AirtimeSave::clockError;
    const uint64_t t = logical(now);
    if (!covered(t)) return AirtimeSave::incomplete;
    const uint64_t used = usage(t);
    if (storage_.hasSaved() && storage_.saved() == used) return AirtimeSave::unchanged;
    if (used > seeed::budgetUs || !store(t, uint32_t(used))) return AirtimeSave::storageError;
    remember(station(), t, ledger_);
    return AirtimeSave::saved;
  }

  // Read-only under the caller's radio guard. Never advance the clock, touch
  // storage or reserve a packet while the sketch is deciding when to sample.
  int32_t timeUntilSendMs(uint64_t now, uint32_t cost) const {
    if (failed_ || !validTime(now) || !validCost(cost)) return -1;
    const uint64_t t = logical(now);
    uint64_t start = earliestStart(now, t);
    uint64_t used = usage(start);
    // Cold-boot debt expires at one hour, before the first minute can expire.
    if (cost > remaining(used) && start < ledger_.recoveryUntil && ledger_.recoveryUsed) {
      start = ledger_.recoveryUntil;
      used = usage(start);
    }
    // Visit overlapping minutes in order, including a possible late timeout.
    // A minute counts until its last instant leaves the rolling window.
    const uint64_t oldest = oldestMinute(start);
    for (size_t i = 0; i < Timeline::slots && cost > remaining(used); ++i) {
      const uint64_t minute = oldest + i;
      const auto &bucket = ledger_.buckets[minute % Timeline::slots];
      if (!bucket.used || bucket.minute != minute) continue;
      used -= bucket.used;
      start = (minute + windowMinutes + 1) * minuteUs;
    }
    if (cost > remaining(used)) return -1;
    const uint64_t delayMs = (start - t + 999) / 1000;
    return delayMs <= INT32_MAX ? int32_t(delayMs) : -1;
  }

  // Single read-only snapshot for all candidate lengths. Use the same
  // deadlines and rolling buckets as prepare(), without reserving flash.
  int32_t availableNowUs(uint64_t now) const {
    if (!loaded_ || failed_ || !validTime(now)) return -1;
    const uint64_t t = logical(now);
    if (earliestStart(now, t) > t) return 0;
    return int32_t(remaining(usage(t)));
  }

  enum class Admission { ready, wait, budget, clock, fault };
  Admission prepare(uint64_t now, uint32_t cost, AirtimeStatus *status = nullptr) {
    if (!clockOk(now)) return Admission::clock;
    if (!validCost(cost)) return Admission::fault;
    const uint64_t t = logical(now);
    const uint64_t used = usage(t);
    const uint32_t left = remaining(used);
    if (status) *status = {left, covered(t)};
    if (earliestStart(now, t) > t) return Admission::wait;
    if (cost > left) return Admission::budget;
    // Finish all flash work before the first carrier-sense sample.
    return cover(t, used, cost) ? Admission::ready : Admission::fault;
  }

  // Caller holds exclusive ownership from prepare through completion.
  bool finish(uint64_t start, uint64_t now, uint32_t cost, uint32_t pause,
              uint64_t period, bool certain) {
    invalidateWake();
    if (!clockOk(start) || !clockOk(now)) return false;
    if (!cost || cost >= seeed::burstExclusiveUs) {
      failed_ = true;
      return false;
    }
    // A failed SetTx could still have launched. Charge at the latest end.
    const uint64_t end = logical(now) + (certain ? 0 : cost);
    const uint64_t minute = end / minuteUs;
    auto &bucket = ledger_.buckets[minute % Timeline::slots];
    if (bucket.minute != minute) bucket = {minute, 0};
    bucket.used += cost;
    ledger_.quietUntil = end + pause;
    next_ = start + period;
    if (certain) remember(station(), end, ledger_);
    return true;
  }
};
}  // namespace detail
}  // namespace WioSX1262JP
