// Deterministic microsecond timer for native RF transaction tests.
#pragma once
#include <cstdint>
namespace fake { inline int64_t us = 0; }
inline int64_t esp_timer_get_time() { return fake::us; }
inline void delayMicroseconds(uint32_t n) { fake::us += n; }
inline void delay(uint32_t n) { fake::us += n * 1000; }
