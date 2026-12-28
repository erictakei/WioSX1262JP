// Arduino text helpers, half-duplex radio, raw listener and RAM simulator.
#pragma once
#include "Settings.h"
#include <stddef.h>
#include <stdint.h>
#include <type_traits>

#if defined(ARDUINO) && !defined(ARDUINO_XIAO_ESP32S3)
#error "WioSX1262JP requires XIAO_ESP32S3"
#endif

namespace WioSX1262JP {
constexpr uint32_t version = 0x000400;  // 0.4.0
constexpr size_t maxFrameSize = 255;

// The W1 source is one 32-bit value. Zero signals an invalid pair.
constexpr uint32_t stationId(uint64_t network, uint64_t device) {
  return network <= UINT16_MAX && device <= UINT16_MAX
      ? (uint32_t(network) << 16) | uint32_t(device) : 0;
}
constexpr uint16_t networkId(uint32_t station) { return uint16_t(station >> 16); }
constexpr uint16_t deviceId(uint32_t station) { return uint16_t(station); }

// Returns zero for invalid lengths. Includes PHY header, CRC and preamble.
uint32_t timeOnAirUs(size_t length);

struct Frame {
  uint8_t bytes[maxFrameSize] = {};
  size_t length = 0;
  uint32_t station = 0;  // W1 source ID, zero for raw RX.
  float rssiDbm = 0;
  float snrDb = 0;
  bool metricsValid = false;
};

enum class Event : uint8_t { idle, received, rejected, fault };
struct Result {
  Event event;
  int16_t error;  // Zero unless fault. Preserve driver errors for diagnostics.
};

enum class TxState : uint8_t { sent, rejected, busy, wait, budget, stale, fault };
struct TxResult {
  TxState state;
  Report report;
  int16_t error = 0;
  bool attempted = false;  // An error after SetTx does not rule out RF.
  AirtimeStatus airtime = {};  // Known headroom before admission. Check historyComplete.
};

// One shared radio. begin copies the profile. It never sends a packet.
namespace Radio {
// Omitted or nullptr uses the stored ID. An override is copied for this session.
int16_t begin(Settings settings = {}, const uint32_t *stationId = nullptr);

// Only the two-part address enables receive filtering by Network ID.
int16_t begin(Settings settings, uint64_t network, uint64_t device);

// Keep numeric zero distinct from nullptr. Validate before narrowing and let
// begin invalidate a previous session on every rejected configuration.
template<typename T, typename = std::enable_if_t<std::is_integral<T>::value>>
inline int16_t begin(Settings settings, T stationId) {
  const uint64_t value = static_cast<uint64_t>(stationId);
  const uint32_t id = value <= UINT32_MAX ? uint32_t(value) : 0;
  return begin(settings, &id);
}
// After begin(), select the lower ARIB unit (one unit at 125 kHz, two at
// 250 kHz). Zero means RX is ready. Getters return a value or negative error.
int16_t setChannel(int64_t channel);
// A fractional channel must never be silently rounded to a working one.
template<typename T, typename = std::enable_if_t<std::is_floating_point<T>::value>>
int16_t setChannel(T) = delete;
int32_t getChannel();
int32_t getFrequencyKHz();

// Signed application bytes after begin(), excluding the W1 header and NUL.
// The first limit ignores temporary waits. Now uses one history snapshot and
// returns zero while blocked. Both return negative errors. Neither senses RF.
int32_t maxPayloadBytes();
int32_t maxPayloadBytesNow();

// Application bytes only. Positive milliseconds until recheck, zero if no
// known wait, negative on error. Only send() checks the channel and transmits.
int32_t timeUntilSendMs(size_t messageBytes);
TxResult send(const uint8_t *bytes, size_t length);
TxResult send(const char *text);
Result poll(Frame &out);
// Commit the current rolling usage before a planned power cut.
AirtimeSave saveAirtime();
}

// One physical device. A repeated begin can recover a failed receiver.
namespace Receiver {
int16_t begin();
Result poll(Frame &out);
}

// Optional for a bench device with the radio fitted. Mutually exclusive with RX.
int16_t parkForBench();

enum class Simulation : uint8_t { invalid, waiting, blocked, simulated };

// No SPI, radio object or signal measurements. Uses the ideal periodic model.
class Bench {
 public:
  void begin(Settings settings = {});
  Simulation simulate(const uint8_t *bytes, size_t length, Frame &out);
  // Text must be NUL terminated. The terminator is excluded from airtime.
  Simulation simulate(const char *text, Frame &out);

 private:
  Settings settings_;
  bool ready_ = false;
  uint32_t sinceMs_ = 0;
};

// Text messages and scheduling for the shared Arduino LoRaJP object.
class SimpleRadio {
 public:
  // Set both IDs before begin to join a project. Omit both for automatic ID.
  void setNetworkId(uint64_t value) { network_ = value; assigned_ = true; }
  void setDeviceId(uint64_t value) { device_ = value; assigned_ = true; }

  // Select the same channel on both peers. Default CH37, 923200 kHz.
  // Before begin(), store the choice. After begin(), switch and resume RX.
  bool setChannel(int64_t channel);
  template<typename T, typename = std::enable_if_t<std::is_floating_point<T>::value>>
  bool setChannel(T) = delete;
  int32_t getChannel() const;
  int32_t getFrequencyKHz() const;

  // Optional before begin. By default a cold boot loses history and clears
  // saved airtime once and keeps the automatic ID. RAM and RTC remain active.
  void setAirtimePersistence(bool enabled) { persistAirtime_ = enabled; }

  // Seconds between optional downward corrections. Zero also disables saving.
  void setNvsWriteIntervalSec(int32_t seconds) { nvsSeconds_ = seconds; }

  // Optional before begin(). Wait at least 10 times each charged duration
  // after TX. Off by default. Required pauses and hourly checks always apply.
  void setTenfoldPause(bool enabled) { tenfoldPause_ = enabled; }

  // Begin once for sending and receiving. The optional timer starts disabled.
  bool begin();
  // Maximum application bytes with these settings, or a negative error.
  // Ignore temporary waits. Use timeUntilSendMs(n) for a particular message.
  int32_t maxPayloadBytes() const;
  // Check direct send() timing without waiting or sensing the channel.
  // Exclude the text terminator and W1 header. Keep the result signed.
  // Positive = milliseconds to recheck, zero = try now, negative = error.
  int32_t timeUntilSendMs(size_t messageBytes) const;
  // One request now, independent of the periodic timer. No queue or retries.
  TxResult send(const char *text);

  // After begin(), set the interval in milliseconds for sendIfReady() only.
  // The first attempt is eligible immediately. Invalid intervals disarm it.
  bool setSendIntervalMs(int64_t intervalMs);

  // With persistence enabled, save live airtime before switching power off.
  // True means committed or already current. No user-supplied usage value.
  bool saveAirtime();

  // Call from loop(). "Ready" means it is time to try sending this text.
  // While waiting, return false immediately without queuing the message.
  // An attempt waits for the radio checks and any transmission to finish.
  // Return true only after local TX completes and listening resumes.
  bool sendIfReady(const char *text);

  // Read senderId() and message() only when receive() returns true.
  bool receive();

  uint32_t senderId() const { return frame_.station; }
  const char *message() const { return reinterpret_cast<const char *>(frame_.bytes); }

 private:
  bool ready_ = false, started_ = false;
  bool tenfoldPause_ = false;
  int32_t frequencyKHz_ = detail::frequencyKHz;
  Frame frame_;
  uint32_t lastMs_ = 0, intervalMs_ = 0;
  bool attempted_ = false, persistAirtime_ = detail::persistAirtime;
  int32_t nvsSeconds_ = detail::nvsWriteIntervalSec;
  // Missing and oversized fields must fail validation before narrowing.
  uint64_t network_ = UINT64_MAX, device_ = UINT64_MAX;
  bool assigned_ = false;
};
}  // namespace WioSX1262JP

// One instance shared by all files in a sketch.
extern WioSX1262JP::SimpleRadio LoRaJP;
