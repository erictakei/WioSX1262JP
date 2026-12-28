// Exercise the variable-length raw frame contract in RAM without accessing hardware.
#include "WioSX1262JP.h"
#include <Arduino.h>
#include <string.h>

namespace WioSX1262JP {
Simulation Bench::simulate(const char *text, Frame &out) {
  const size_t length = text ? strnlen(text, maxFrameSize + 1) : 0;
  return simulate(reinterpret_cast<const uint8_t *>(text), length, out);
}

void Bench::begin(Settings settings) {
  settings_ = settings;
  sinceMs_ = millis();
  ready_ = true;
}

Simulation Bench::simulate(const uint8_t *bytes, size_t length, Frame &out) {
  if (!ready_ || !bytes || !length || length > maxFrameSize) {
    out = {};
    return Simulation::invalid;
  }
  Settings s = settings_;
  s.payloadBytes = int32_t(length);
  const Report report = check(s);
  if (report.has(Level::error) || report.has(Level::unsupported) ||
      (settings_.payloadBytes && settings_.payloadBytes != s.payloadBytes)) {
    out = {};
    return Simulation::blocked;
  }
  const uint32_t now = millis();
  if (uint32_t(now - sinceMs_) < uint32_t(s.periodMs)) {
    out = {};
    return Simulation::waiting;
  }
  Frame candidate;
  memcpy(candidate.bytes, bytes, length);
  candidate.length = length;
  sinceMs_ = now;
  out = candidate;
  return Simulation::simulated;
}
}  // namespace WioSX1262JP
