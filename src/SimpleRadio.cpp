// Arduino text helpers. Radio::send owns every channel check and transmission.
#include "WioSX1262JP.h"
#include "detail/Channel.h"
#include <Arduino.h>
#include <string.h>

WioSX1262JP::SimpleRadio LoRaJP;

namespace WioSX1262JP {
bool SimpleRadio::setChannel(int64_t channel) {
  const int32_t kHz = detail::channelKHz(channel, detail::bandwidthKHz);
  if (started_) {
    // Never turn a failed live switch into a pending selection.
    if (!ready_) return false;
    const int16_t error = Radio::setChannel(channel);
    if (error) {
      // Input and ownership errors leave the old session intact.
      if (error != detail::badSettings && error != detail::inUse) ready_ = false;
      return false;
    }
  } else {
    Settings next;
    next.frequencyKHz = kHz;
    next.periodMs = 0;
    if (!detail::validRadioProfile(next)) {
      // A sketch that ignores this error must not start on the default channel.
      frequencyKHz_ = 0;
      return false;
    }
  }
  frequencyKHz_ = kHz;
  return true;
}

int32_t SimpleRadio::getFrequencyKHz() const {
  return started_ ? Radio::getFrequencyKHz() : frequencyKHz_;
}

int32_t SimpleRadio::getChannel() const {
  return detail::channelNumber(getFrequencyKHz());
}

bool SimpleRadio::begin() {
  started_ = ready_ = false;
  frame_ = {};
  intervalMs_ = 0;
  attempted_ = false;
  if (!frequencyKHz_) return false;
  Settings settings;
  settings.frequencyKHz = frequencyKHz_;
  // The timer belongs to the sketch. It must never delay a separate alarm.
  settings.periodMs = 0;
  settings.nvsWriteIntervalSec = nvsSeconds_;
  settings.persistAirtime = persistAirtime_;
  settings.tenfoldPause = tenfoldPause_;
  const auto status = assigned_ ? Radio::begin(settings, network_, device_)
                                : Radio::begin(settings);
  started_ = ready_ = status == 0;
  return ready_;
}

int32_t SimpleRadio::maxPayloadBytes() const {
  return ready_ ? Radio::maxPayloadBytes() : detail::unavailable;
}

int32_t SimpleRadio::timeUntilSendMs(size_t messageBytes) const {
  return ready_ ? Radio::timeUntilSendMs(messageBytes) : detail::unavailable;
}

TxResult SimpleRadio::send(const char *text) {
  if (!ready_) return {TxState::fault, {}, detail::unavailable};
  const auto result = Radio::send(text);
  if (result.state == TxState::fault) ready_ = false;
  return result;
}

bool SimpleRadio::setSendIntervalMs(int64_t intervalMs) {
  // Keep the last attempt when changing the interval. Repeated calls cannot
  // create extra first attempts. Invalid input turns the timer off.
  intervalMs_ = ready_ && intervalMs > 0 && intervalMs <= INT32_MAX
      ? uint32_t(intervalMs) : 0;
  return intervalMs_ != 0;
}

bool SimpleRadio::sendIfReady(const char *text) {
  if (!ready_ || !intervalMs_) return false;
  if (attempted_ && uint32_t(millis() - lastMs_) < intervalMs_) return false;
  const auto tx = send(text);
  if (tx.state == TxState::wait) return false;  // No sensing or TX yet.

  // One slot per attempt, including busy. Skip missed slots after a slow loop.
  lastMs_ = millis();
  attempted_ = true;
  return tx.state == TxState::sent;
}

bool SimpleRadio::saveAirtime() {
  if (!ready_) return false;
  const auto result = Radio::saveAirtime();
  if (result == AirtimeSave::storageError || result == AirtimeSave::clockError)
    ready_ = false;
  return result == AirtimeSave::saved || result == AirtimeSave::unchanged;
}

bool SimpleRadio::receive() {
  if (!ready_) return false;
  const auto rx = Radio::poll(frame_);
  if (rx.event == Event::fault) ready_ = false;
  if (rx.event != Event::received) return false;
  // W1 strips five bytes, leaving room for a terminator. Reject embedded
  // zeros so a binary frame cannot appear as a truncated text message.
  if (frame_.length >= sizeof(frame_.bytes) ||
      memchr(frame_.bytes, 0, frame_.length)) {
    frame_ = {};
    return false;
  }
  frame_.bytes[frame_.length] = 0;
  return true;
}
}  // namespace WioSX1262JP
