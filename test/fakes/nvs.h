// In-memory NVS with separate ID and reservation counters. Close discards
// uncommitted edits, as if power were lost before a successful commit.
#pragma once
#include <cassert>
#include <cstdint>
#include <cstring>
using nvs_handle_t = int;
constexpr int ESP_OK = 0, ESP_ERR_NVS_NOT_FOUND = 1, NVS_READWRITE = 2;
namespace fake {
inline bool written = false;
inline int saves = 0, reservations = 0, erases = 0, commits = 0;
inline int storageFail = 0;
inline uint8_t blob[16] = {}, pendingBlob[16] = {};
inline uint64_t air = 0, pendingAir = 0;
inline bool idDirty = false, airDirty = false;
}
inline int nvs_open(const char *name, int, int *out) {
  assert(!strcmp(name, "wiolorajp"));
  *out = 1;
  return fake::storageFail == 1 ? -1 : 0;
}
inline int nvs_get_blob(int, const char *key, void *p, size_t *n) {
  assert(!strcmp(key, "ledger") && *n == sizeof(fake::blob));
  if (fake::storageFail == 2) return -1;
  if (!fake::written) return ESP_ERR_NVS_NOT_FOUND;
  memcpy(p, fake::blob, *n);
  return ESP_OK;
}
inline int nvs_set_blob(int, const char *key, const void *p, size_t n) {
  assert(!strcmp(key, "ledger") && n == sizeof(fake::blob));
  if (fake::storageFail == 3) return -1;
  memcpy(fake::pendingBlob, p, n);
  fake::idDirty = true;
  return ESP_OK;
}
inline int nvs_get_u64(int, const char *key, uint64_t *value) {
  assert(!strcmp(key, "air_v1"));
  if (fake::storageFail == 5) return -1;
  if (!fake::air) return ESP_ERR_NVS_NOT_FOUND;
  *value = fake::air;
  return ESP_OK;
}
inline int nvs_set_u64(int, const char *key, uint64_t value) {
  assert(!strcmp(key, "air_v1") && value);
  if (fake::storageFail == 3) return -1;
  fake::pendingAir = value;
  fake::airDirty = true;
  return ESP_OK;
}
inline int nvs_erase_key(int, const char *key) {
  assert(!strcmp(key, "air_v1") && fake::air);
  if (fake::storageFail == 3) return -1;
  fake::pendingAir = 0;
  fake::airDirty = true;
  return ESP_OK;
}
inline int nvs_commit(int) {
  using namespace fake;
  assert(idDirty || airDirty);
  if (storageFail == 4) return -1;
  if (idDirty) {
    memcpy(blob, pendingBlob, sizeof(blob));
    written = true;
    ++saves;
    idDirty = false;
  }
  if (airDirty) {
    air = pendingAir;
    if (air) ++reservations;
    else ++erases;
    airDirty = false;
  }
  ++commits;
  return ESP_OK;
}
inline void nvs_close(int) { fake::idDirty = fake::airDirty = false; }
