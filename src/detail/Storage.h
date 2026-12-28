// ESP32 NVS. Keep the persistent identity separate from optional airtime debt.
#pragma once
#include "Wake.h"
#include <esp_random.h>
#include <nvs.h>

namespace WioSX1262JP {
namespace detail {
class Storage {
  // Preserve the 16-byte station record. Never trust old, untimed ceilings.
  struct Record {
    uint64_t station;
    uint32_t ceiling, inverse;
  };
  static constexpr const char *airKey = "air_v1";
  uint64_t station_ = 0;
  uint32_t saved_ = 0;
  bool hasSaved_ = false, writeFailed_ = false;

  // A single scalar holds the upper bound and a station-dependent check word.
  static uint64_t encode(uint64_t id, uint32_t us) {
    const uint32_t check = ~us ^ uint32_t(id) ^ uint32_t(id >> 32);
    return (uint64_t(check) << 32) | us;
  }

  bool commit(nvs_handle_t h, bool changed) {
    // A failed commit may still be visible to reads in this boot.
    if (!changed || nvs_commit(h) != ESP_OK) writeFailed_ = true;
    return !writeFailed_;
  }

  bool read(nvs_handle_t h, bool clear, uint32_t &prior) {
    Record id = {};
    size_t size = sizeof(id);
    const auto status = nvs_get_blob(h, "ledger", &id, &size);
    const bool fresh = status == ESP_ERR_NVS_NOT_FOUND;
    if (!fresh && (status != ESP_OK || size != sizeof(id) || !id.station ||
                   id.ceiling > seeed::budgetUs || id.inverse != ~id.ceiling)) return false;

    uint64_t air = 0;
    const auto found = nvs_get_u64(h, airKey, &air);
    if (found != ESP_OK && found != ESP_ERR_NVS_NOT_FOUND) return false;
    prior = 0;
    hasSaved_ = false;
    if (found == ESP_OK) {
      const uint32_t us = uint32_t(air);
      if (!clear && !fresh) {
        if (us > seeed::budgetUs || air != encode(id.station, us)) return false;
        // A verified zero after an idle hour differs from a missing record.
        prior = us;
        hasSaved_ = true;
      }
      // Remove an orphan before creating a new identity, even if the random
      // generator happens to return the same value after a partial erase.
      if ((clear || fresh) && !commit(h, nvs_erase_key(h, airKey) == ESP_OK)) return false;
    }
    if (fresh || (clear && id.ceiling)) {
      if (fresh) {
        invalidateWake();
        esp_fill_random(&id.station, sizeof(id.station));
      }
      id.ceiling = 0;
      id.inverse = UINT32_MAX;
      if (!id.station || !commit(h, nvs_set_blob(h, "ledger", &id, sizeof(id)) == ESP_OK))
        return false;
    }
    station_ = id.station;
    saved_ = prior;  // A cleared record never supplies recovery credit.
    return true;
  }

 public:
  uint64_t station() const { return station_; }
  uint32_t saved() const { return saved_; }
  bool hasSaved() const { return hasSaved_; }

  bool load(bool clear, uint32_t &prior) {
    nvs_handle_t h;
    if (writeFailed_ || nvs_open("wiolorajp", NVS_READWRITE, &h) != ESP_OK) return false;
    const bool ok = read(h, clear, prior);
    nvs_close(h);
    return ok;
  }

  bool reserve(uint32_t us) {
    nvs_handle_t h;
    if (writeFailed_ || nvs_open("wiolorajp", NVS_READWRITE, &h) != ESP_OK) return false;
    const bool ok = commit(h, nvs_set_u64(h, airKey, encode(station_, us)) == ESP_OK);
    nvs_close(h);
    if (ok) {
      saved_ = us;
      hasSaved_ = true;
    }
    return ok;
  }
};
}  // namespace detail
}  // namespace WioSX1262JP
