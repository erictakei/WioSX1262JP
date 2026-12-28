// Compile-only compatibility probe for RadioLib 7.7.1. Never run on a radio.
// This deliberately incomplete type denies staged modes and is not an adapter.
#include <RadioLib.h>
#include <type_traits>

#if RADIOLIB_VERSION != 0x07070100
#error "Review the RadioLib integration points again before changing versions"
#endif
namespace {
class Probe final : public SX1262 {
 public:
  using SX1262::SX1262;
  int16_t stageMode(RadioModeType_t, RadioModeConfig_t *) override {
    return RADIOLIB_ERR_UNSUPPORTED;
  }
  int16_t launchMode() override { return RADIOLIB_ERR_UNSUPPORTED; }
  int16_t setFrequency(float) override { return RADIOLIB_ERR_UNSUPPORTED; }
  int16_t checkOutputPower(int8_t, int8_t *) override { return RADIOLIB_ERR_UNSUPPORTED; }
  int16_t setOutputPower(int8_t) override { return RADIOLIB_ERR_UNSUPPORTED; }
};
static_assert(std::is_constructible<Probe, Module *>::value, "Expected a module-based driver");
static_assert(std::is_constructible<LoRaWANNode, Probe *, decltype(&AS923)>::value,
              "Expected an injectable physical layer");
}  // namespace
