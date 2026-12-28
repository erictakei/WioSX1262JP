// Own the XIAO B2B pins and radio here so consumers cannot reconfigure the PHY.
#include "WioSX1262JP.h"
#include "detail/Profile.h"
#include <Arduino.h>
#include <RadioLib.h>
#include <atomic>
#include "detail/Transmit.h"
#include "detail/Channel.h"
#include "detail/Payload.h"
#include "detail/Receive.h"

namespace WioSX1262JP {
namespace {
using detail::rfSwitch;
using detail::dio1;
constexpr int cs = 41, reset = 42, busy = detail::busyPin;
using detail::badSettings;
using detail::inUse;
Settings profile;
uint32_t activeStation = 0;
bool filterNetwork = false;
detail::History history;
using detail::unavailable;
constexpr int16_t spiFailed = -30003;
enum class Role { none, receive, park, duplex };
Role owner = Role::none;
int16_t status = unavailable;
std::atomic_flag active = ATOMIC_FLAG_INIT;
struct Guard {
  bool acquired = !active.test_and_set();
  ~Guard() { if (acquired) active.clear(); }

  int16_t duplexStatus() const {
    if (!acquired) return inUse;
    if (owner != Role::duplex) return unavailable;
    if (status) return status < 0 ? status : unavailable;
    return 0;
  }
};

// Delay construction until a hardware operation. The simulator never needs SPI.
class B2B final : public SX1262 {
 public:
  using SX1262::SX1262;
  // Avoid the optimized PA table even during RadioLib initialization.
  int16_t setOutputPower(int8_t power) override {
    if (power < detail::minPowerDbm || power > detail::seeed::maxPowerDbm || power != profile.powerDbm) return badSettings;
    return SX1262::setOutputPower(power, false);
  }
};
struct Device {
  Module mod{cs, dio1, reset, busy, SPI, SPISettings(2000000, MSBFIRST, SPI_MODE0)};
  B2B radio{&mod};
};
Device &device() { static Device instance; return instance; }

int16_t initialize(Role requested, Settings s = {}, const uint32_t *stationId = nullptr,
                   bool grouped = false) {
  Guard guard;
  if (!guard.acquired || (owner != Role::none && owner != requested)) return inUse;
  if (requested == Role::duplex) {
    // Rejected reconfiguration also invalidates a previously working session.
    if (!detail::validRadioProfile(s)) return status = badSettings;
    const uint32_t id = stationId ? *stationId : 0;
    if (stationId && !id) return status = badSettings;
    // Airtime and sleep credit remain device-wide even with a manual ID.
    if (!history.loadStation(s.persistAirtime ? s.nvsWriteIntervalSec : 0)) return status = detail::badStorage;
    filterNetwork = grouped;
    activeStation = stationId ? id : detail::wireStation(history.station());
  } else if (status == 0) return 0;
  profile = s;
  owner = requested;
  pinMode(rfSwitch, OUTPUT);
  digitalWrite(rfSwitch, LOW);
  if (!SPI.begin(SCK, MISO, MOSI, cs)) return status = spiFailed;
  auto &radio = device().radio;
  ConfigLoRa_t cfg;
  cfg.frequency = s.frequencyKHz / 1000.0f;
  cfg.bandwidth = s.bandwidthKHz;
  cfg.spreadingFactor = s.sf;
  cfg.codingRate = s.codingRate;
  cfg.syncWord = detail::syncWord;
  cfg.power = s.powerDbm;
  cfg.preambleLength = s.preamble;
  radio.tcxoVoltage = detail::tcxoV;
  // RadioLib 7.7.1 configures the SX1262 DIO2 switch during begin().
  status = radio.begin(cfg);
  if (!status) status = radio.explicitHeader();
  if (!status) status = radio.setCRC(2);
  // Start expiry clocks only after the modem has stopped any previous TX.
  if (!status && requested == Role::duplex && !history.begin()) return status = detail::badClock;
  if (!status && requested == Role::park) return status = radio.sleep(true);
  if (!status) {
    digitalWrite(rfSwitch, HIGH);
    status = radio.startReceive();
  }
  if (status) digitalWrite(rfSwitch, LOW);
  return status;
}

Result fault(int16_t error) {
  digitalWrite(rfSwitch, LOW);
  status = error;
  return {Event::fault, error};
}

Result receive(Role expected, Frame &out) {
  out = {};
  Guard guard;
  if (!guard.acquired) return {Event::fault, inUse};
  if (owner != expected) return {Event::fault, unavailable};
  if (status) return {Event::fault, status};
  if (digitalRead(dio1) != HIGH) return {Event::idle, 0};
  auto &dev = device();
  int16_t err = dev.radio.standby();
  if (err) return fault(err);
  Frame candidate;
  const Result result = detail::snapshot(dev.mod, profile.codingRate, candidate);
  if (result.event == Event::fault) return fault(result.error);
  // Resume listening after bad frames too. Never return stale or partial data.
  err = dev.radio.clearIrqFlags(RADIOLIB_SX126X_IRQ_ALL);
  if (!err) err = dev.radio.startReceive();
  if (err) return fault(err);
  if (result.event == Event::received) {
    if (expected == Role::duplex && !detail::decode(candidate, filterNetwork ? activeStation : 0))
      return {Event::rejected, 0};
    out = candidate;
  }
  return result;
}

// The only SetTx site is private to the device owner. No external plan is accepted.
int16_t transmit(Device &dev, const Frame &wire, TxResult &result) {
  auto &mod = dev.mod;
  auto &radio = dev.radio;
  const auto &s = profile;
  const Report &r = result.report;
  uint64_t last = 0;
  bool clear = false;
  int16_t err = detail::sense(mod, radio, s, result.state, last, clear);
  if (err || !clear) return err;
  // RX is already awake. Keep the TCXO running through packet staging
  // and skip the wake-up NOP. Do not add a delay after the last sample.
  err = radio.standby(RADIOLIB_SX126X_STANDBY_XOSC, false);
  if (!err) err = radio.setBandwidth(s.bandwidthKHz);
  if (err) return err;
  if (radio.getTimeOnAir(wire.length) != r.airtimeUs) return detail::badTime;
  RadioModeConfig_t cfg = {};
  cfg.transmit.data = wire.bytes;
  cfg.transmit.len = wire.length;
  cfg.transmit.addr = 0;
  err = radio.stageMode(RADIOLIB_RADIO_MODE_TX, &cfg);
  if (err) return err;

  // RadioLib 7.7.1 launchMode uses SetTx(0). Use the same checked SPI command
  // with a finite silicon timeout. Do not queue behind BUSY after the final check.
  const uint32_t ticks = r.timeoutTicks;
  if (!ticks || ticks >= 0xffffff) return detail::badTime;
  const uint8_t timeout[] = {uint8_t(ticks >> 16), uint8_t(ticks >> 8), uint8_t(ticks)};
  digitalWrite(rfSwitch, LOW);
  if (digitalRead(detail::busyPin) || digitalRead(dio1)) {
    result.state = TxState::stale;
    return 0;
  }
  const uint64_t start = esp_timer_get_time();
  if (!history.clockOk(start) || start < last) return detail::badClock;
  if (start - last > detail::maxAgeUs) {
    result.state = TxState::stale;
    return 0;
  }
  detail::invalidateWake();
  result.attempted = true;
  err = mod.SPIwriteStream(RADIOLIB_SX126X_CMD_SET_TX, timeout, 3, false, false);
  // Preemption during the SPI write can only be detected afterwards.
  // Stop on return and charge the attempt even if delivery is uncertain.
  const uint64_t issued = esp_timer_get_time();
  if (!err && (issued < start || issued - last > detail::maxAgeUs)) err = detail::lateLaunch;
  if (!err) err = detail::awaitDone(mod, start, r.reservedUs);
  // Even a failed write may have reached the chip. Charge the full reservation.
  const uint64_t end = esp_timer_get_time();
  if (!history.finish(issued, end, r.reservedUs, r.minPauseUs,
                      uint64_t(s.periodMs) * 1000, err == 0)) return detail::badClock;
  if (!err) result.state = TxState::sent;
  return err;
}
}  // namespace

int16_t parkForBench() { return initialize(Role::park); }
int16_t Receiver::begin() { return initialize(Role::receive); }
Result Receiver::poll(Frame &out) { return receive(Role::receive, out); }
int16_t Radio::begin(Settings s, const uint32_t *id) { return initialize(Role::duplex, s, id); }
int16_t Radio::begin(Settings s, uint64_t network, uint64_t device) {
  const uint32_t id = stationId(network, device);
  return initialize(Role::duplex, s, &id, true);
}
Result Radio::poll(Frame &out) { return receive(Role::duplex, out); }

int32_t Radio::getFrequencyKHz() {
  Guard guard;
  if (const int16_t err = guard.duplexStatus()) return err;
  return profile.frequencyKHz;
}

int32_t Radio::getChannel() { return detail::channelNumber(getFrequencyKHz()); }

int16_t Radio::setChannel(int64_t channel) {
  Guard guard;
  if (const int16_t err = guard.duplexStatus()) return err;
  Settings next = profile;
  next.frequencyKHz = detail::channelKHz(channel, profile.bandwidthKHz);
  if (!detail::validRadioProfile(next)) return badSettings;
  if (next.frequencyKHz == profile.frequencyKHz) return 0;

  // Keep the current identity, pause, period and airtime history. A retune
  // discards pending RX data. Publish the new center only after RX resumes.
  auto &radio = device().radio;
  int16_t err = radio.standby();
  if (!err) err = radio.setFrequency(next.frequencyKHz / 1000.0f);
  if (!err) err = radio.clearIrqFlags(RADIOLIB_SX126X_IRQ_ALL);
  if (!err) err = radio.startReceive();
  if (err) return fault(err).error;
  profile = next;
  return 0;
}

int32_t Radio::maxPayloadBytes() {
  Guard guard;
  if (const int16_t err = guard.duplexStatus()) return err;
  return detail::payloadLimit(profile, detail::seeed::budgetUs);
}

int32_t Radio::maxPayloadBytesNow() {
  Guard guard;
  if (const int16_t err = guard.duplexStatus()) return err;
  const int32_t available = history.availableNowUs(esp_timer_get_time());
  if (available < 0) return detail::badClock;
  return available ? detail::payloadLimit(profile, uint32_t(available)) : 0;
}

int32_t Radio::timeUntilSendMs(size_t messageBytes) {
  Guard guard;
  if (const int16_t err = guard.duplexStatus()) return err;
  const Report plan = checkPacket(profile, messageBytes);
  if (plan.has(Level::error) || plan.has(Level::unsupported)) return badSettings;
  const int32_t waitMs = history.timeUntilSendMs(esp_timer_get_time(), plan.reservedUs);
  return waitMs < 0 ? detail::badClock : waitMs;
}

AirtimeSave Radio::saveAirtime() {
  Guard guard;
  if (!guard.acquired) return AirtimeSave::busy;
  if (owner != Role::duplex || status) return AirtimeSave::unavailable;
  const auto result = history.save(esp_timer_get_time());
  if (result == AirtimeSave::storageError) fault(detail::badStorage);
  if (result == AirtimeSave::clockError) fault(detail::badClock);
  return result;
}

TxResult Radio::send(const char *text) {
  const size_t n = text ? strnlen(text, maxFrameSize + 1) : 0;
  return send(reinterpret_cast<const uint8_t *>(text), n);
}
TxResult Radio::send(const uint8_t *bytes, size_t n) {
  Guard guard;
  if (!guard.acquired) return {TxState::fault, {}, inUse};
  if (owner != Role::duplex) return {TxState::fault, {}, unavailable};
  if (status) return {TxState::fault, {}, status};
  Report plan = checkPacket(profile, n);
  if (!bytes) plan.findings |= uint32_t(1) << unsigned(Issue::buffer);
  if (plan.has(Level::error) || plan.has(Level::unsupported)) return {TxState::rejected, plan};
  using Admission = detail::History::Admission;
  TxResult result{TxState::fault, plan};
  switch (history.prepare(esp_timer_get_time(), plan.reservedUs, &result.airtime)) {
    case Admission::wait: return {TxState::wait, plan, 0, false, result.airtime};
    case Admission::budget: return {TxState::budget, plan, 0, false, result.airtime};
    case Admission::clock: return {TxState::fault, plan, fault(detail::badClock).error};
    case Admission::fault: return {TxState::fault, plan, fault(detail::badStorage).error};
    case Admission::ready: break;
  }
  Frame wire;
  if (!detail::encode(wire, activeStation, bytes, n))
    return {TxState::fault, plan, fault(detail::badStorage).error};
  auto &dev = device();
  const int16_t err = transmit(dev, wire, result);
  // Always stop before restoring RX. On any error latch the fault until begin.
  int16_t restore = dev.radio.standby();
  if (!err && !restore) restore = dev.radio.setBandwidth(profile.bandwidthKHz);
  if (!err && !restore) restore = dev.radio.clearIrqFlags(RADIOLIB_SX126X_IRQ_ALL);
  if (!err && !restore) {
    digitalWrite(rfSwitch, HIGH);
    restore = dev.radio.startReceive();
  }
  if (err || restore) {
    result.error = fault(err ? err : restore).error;
    result.state = TxState::fault;
  }
  return result;
}
}  // namespace WioSX1262JP
