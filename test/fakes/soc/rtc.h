// Retained raw RTC ticks, independent of the volatile monotonic timer.
#pragma once
#include <cstdint>
constexpr int SOC_RTC_SLOW_CLK_SRC_RC_SLOW = 0;
namespace fake {
inline uint64_t ticksRtc = 1;
inline int rtcSource = SOC_RTC_SLOW_CLK_SRC_RC_SLOW;
}
inline int rtc_clk_slow_src_get() { return fake::rtcSource; }
inline uint64_t rtc_time_get() { return fake::ticksRtc; }
