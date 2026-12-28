// Synthetic station identifier for frame checks.
#pragma once
#include <cstring>
inline void esp_fill_random(void *p, size_t n) { memset(p, 42, n); }
