// Simulate the reset source without resetting the retained RTC fields.
#pragma once
constexpr int ESP_RST_DEEPSLEEP = 1;
namespace fake { inline int resetReason = 0; }
inline int esp_reset_reason() { return fake::resetReason; }
