#!/bin/sh
# Run offline native tests on the same .cpp files Arduino compiles.
set -eu
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -f "$tmp/timing" "$tmp/rx" "$tmp/tx" "$tmp/history" "$tmp/settings" "$tmp/consumer" "$tmp/reject.o"; rmdir "$tmp"' EXIT
build_native() {
  "${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -Itest/fakes -Isrc "$@"
}
build_native test/settings.cpp src/Settings.cpp src/Bench.cpp -o "$tmp/settings"
"$tmp/settings"
# Compile the other library through its public header. The fixture owns no JP rules.
consumer=test/fixtures/WioLoRaWANJP
version=$(sed -n 's/^version=//p' library.properties)
grep -Fxq "depends=WioSX1262JP (=$version)" "$consumer/library.properties" || {
  echo "Review and update the consumer fixture's dependency on WioSX1262JP $version." >&2
  exit 1
}
build_native -I"$consumer/src" test/wan_consumer.cpp src/Settings.cpp -o "$tmp/consumer"
"$tmp/consumer"
echo "Direct LoRa and adapter checks agree."
build_native -DARDUINO_XIAO_ESP32S3 -DCONFIG_IDF_TARGET_ESP32S3 test/receiver.cpp src/Receiver.cpp src/Settings.cpp -o "$tmp/rx"
"$tmp/rx"
"$tmp/rx" park
build_native -DARDUINO_XIAO_ESP32S3 -DCONFIG_IDF_TARGET_ESP32S3 test/transmit.cpp src/Receiver.cpp src/Settings.cpp -o "$tmp/tx"
"$tmp/tx"
build_native -DARDUINO_XIAO_ESP32S3 -DCONFIG_IDF_TARGET_ESP32S3 test/examples.cpp src/SimpleRadio.cpp src/Receiver.cpp src/Settings.cpp -o "$tmp/tx"
"$tmp/tx"
"$tmp/tx" duplex
"$tmp/tx" first-busy
"$tmp/tx" mixed
build_native -DARDUINO_XIAO_ESP32S3 -DCONFIG_IDF_TARGET_ESP32S3 -I"$consumer/src" \
  test/utility_examples.cpp src/Bench.cpp src/SimpleRadio.cpp src/Receiver.cpp src/Settings.cpp -o "$tmp/tx"
"$tmp/tx"
"$tmp/tx" channel
"$tmp/tx" listener
echo "Simulation, channel selection and receive-only examples passed."
build_native -DARDUINO_XIAO_ESP32S3 -DCONFIG_IDF_TARGET_ESP32S3 test/channel.cpp src/SimpleRadio.cpp src/Receiver.cpp src/Settings.cpp -o "$tmp/tx"
for scenario in simple grid faults raw; do
  "$tmp/tx" "$scenario"
done
echo "Manual channel selection, RX, airtime and fault checks passed."
build_native -DARDUINO_XIAO_ESP32S3 -DCONFIG_IDF_TARGET_ESP32S3 test/payload.cpp src/SimpleRadio.cpp src/Receiver.cpp src/Settings.cpp -o "$tmp/tx"
for scenario in pauses budget profiles recovery uncertain wake listener monitor; do
  "$tmp/tx" "$scenario"
done
echo "Configured and live payload limits, tenfold pause and recovery checks passed."
build_native -DARDUINO_XIAO_ESP32S3 -DCONFIG_IDF_TARGET_ESP32S3 test/mixed.cpp src/SimpleRadio.cpp src/Receiver.cpp src/Settings.cpp -o "$tmp/tx"
"$tmp/tx"
"$tmp/tx" recovered
build_native -DARDUINO_XIAO_ESP32S3 -DCONFIG_IDF_TARGET_ESP32S3 test/report_timing.cpp src/SimpleRadio.cpp src/Receiver.cpp src/Settings.cpp -o "$tmp/tx"
for scenario in periodic init-failure tick weather door blocked; do
  "$tmp/tx" "$scenario"
done
echo "Report timing, sample freshness and captured alarms passed."
build_native -DARDUINO_XIAO_ESP32S3 -DCONFIG_IDF_TARGET_ESP32S3 test/send_wait.cpp src/SimpleRadio.cpp src/Receiver.cpp src/Settings.cpp -o "$tmp/tx"
for scenario in weather changed batches recovery restored period; do
  "$tmp/tx" "$scenario"
done
echo "Send wait API and admission boundary checks passed."
build_native -DARDUINO_XIAO_ESP32S3 -DCONFIG_IDF_TARGET_ESP32S3 test/save_airtime.cpp src/SimpleRadio.cpp src/Receiver.cpp src/Settings.cpp -o "$tmp/tx"
"$tmp/tx"
"$tmp/tx" failure
build_native -O2 -DARDUINO_XIAO_ESP32S3 -DCONFIG_IDF_TARGET_ESP32S3 test/rate_guard.cpp src/Receiver.cpp src/Settings.cpp -o "$tmp/tx"
"$tmp/tx"
for test_file in test/history.cpp test/airtime_storage.cpp; do
  build_native "$test_file" -o "$tmp/history"
  "$tmp/history"
done
echo "Guarded TX/RX, simulated failures, restart and rolling budget checks passed."
if build_native -c src/Receiver.cpp -o "$tmp/reject.o" 2>/dev/null; then
  echo 'Unexpected board accepted' >&2
  exit 1
fi
for expr in 'Radio::setChannel(37.5)' 'SimpleRadio{}.setChannel(37.5f)' 'Radio::radio()' 'Radio::setFrequency(920.6)' 'Radio::setOutputPower(22)' 'Radio::launchMode()' 'Receiver::transmit(nullptr, 20)' 'Receiver::transmit()' 'Receiver::setFrequency(920.6)' 'Receiver::radio()' 'Receiver::setOutputPower(22)'; do
  if printf '#include <WioSX1262JP.h>\nvoid f(){ WioSX1262JP::%s; }\n' "$expr" |
    build_native -x c++ -c - -o "$tmp/reject.o" 2>/dev/null; then
    echo "Unexpected API $expr" >&2
    exit 1
  fi
done
# Keep the public license link valid in source archives.
grep -Fq '[MIT License](LICENSE)' README.md
grep -Fxq 'MIT License' LICENSE
# Keep the supported kit and the standalone module easy to distinguish.
for product in Wio-SX1262-with-XIAO-ESP32S3-p-5982 Wio-SX1262-Wireless-Module-p-5981; do
  grep -Fq "(https://www.seeedstudio.com/$product.html)" README.md
done
grep -Fq '(https://wiki.seeedstudio.com/wio_sx1262_with_xiao_esp32s3_kit/)' README.md
grep -Fq '(https://wiki.seeedstudio.com/wio_sx1262/)' README.md
# Both development clients should find the same design principles.
test -s docs/design-principles.md
grep -Fq '(docs/design-principles.md)' AGENTS.md
grep -Fxq '@AGENTS.md' CLAUDE.md
# The README and both client skills must point to the same Giteki reference.
giteki=docs/japan-giteki.md
test -s "$giteki"
grep -Fq "($giteki)" README.md
grep -Fq "$giteki" .agents/skills/wio-sx1262-jp/SKILL.md
cmp .agents/skills/wio-sx1262-jp/SKILL.md .claude/skills/wio-sx1262-jp/SKILL.md
# Exercise the same command a user or AI assistant would call.
python3 test/check_cli.py
python3 test/api_docs.py
python3 test/planner.py
if [ -n "${RADIOLIB_SRC:-}" ]; then
  "${CXX:-c++}" -std=c++17 -I"$RADIOLIB_SRC" -fsyntax-only test/lorawan_compile.cpp
  echo "RadioLib 7.7.1 LoRaWAN constructor and override probe compiled."
fi
if [ -n "${RADIOLIB_ARCHIVE:-}" ]; then
  "${CXX:-c++}" -std=c++20 -Isrc -I"${RADIOLIB_SRC:?Specify RadioLib 7.7.1 src}" \
    test/phy_timing.cpp src/Settings.cpp "$RADIOLIB_ARCHIVE" -o "$tmp/timing"
  "$tmp/timing"
fi
echo "Native settings, simulation, radio, skill parity and API checks passed."
