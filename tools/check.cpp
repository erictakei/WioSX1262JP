// Offline JSON interface. Only integer key=value arguments are accepted.
#include <WioSX1262JP.h>
#include <charconv>
#include <cstdio>
#include <string_view>

using namespace WioSX1262JP;

struct Option {
  const char *key;
  int32_t Settings::*field;
  bool seen = false;
};

int main(int argc, char **argv) {
  Settings s;
  bool packet = false, persistenceSeen = false, pauseSeen = false;
  int32_t applicationBytes = 0;
  Option options[] = {
    {"payloadBytes", &Settings::payloadBytes}, {"frequencyKHz", &Settings::frequencyKHz},
    {"bandwidthKHz", &Settings::bandwidthKHz}, {"powerDbm", &Settings::powerDbm},
    {"sf", &Settings::sf}, {"codingRate", &Settings::codingRate},
    {"preamble", &Settings::preamble}, {"senseUs", &Settings::senseUs},
    {"senseWidthKHz", &Settings::senseWidthKHz}, {"busyDbm", &Settings::busyDbm},
    {"periodMs", &Settings::periodMs}, {"nvsWriteIntervalSec", &Settings::nvsWriteIntervalSec}
  };
  for (int i = 1; i < argc; ++i) {
    std::string_view arg = argv[i];
    const auto pos = arg.find('=');
    bool parsed = false;
    if (!pauseSeen && (arg == "tenfoldPause=0" || arg == "tenfoldPause=1")) {
      s.tenfoldPause = arg.back() == '1';
      pauseSeen = true;
      continue;
    }
    if (!persistenceSeen && (arg == "persistAirtime=0" || arg == "persistAirtime=1")) {
      s.persistAirtime = arg.back() == '1';
      persistenceSeen = true;
      continue;
    }
    if (pos != arg.npos && arg.substr(0, pos) == "applicationBytes" && !packet) {
      const auto end = arg.data() + arg.size();
      auto value = std::from_chars(arg.data() + pos + 1, end, applicationBytes);
      parsed = packet = value.ec == std::errc{} && value.ptr == end;
    }
    for (auto &opt : options) {
      if (pos == arg.npos || opt.seen || arg.substr(0, pos) != opt.key) continue;
      const auto end = arg.data() + arg.size();
      auto value = std::from_chars(arg.data() + pos + 1, end, s.*opt.field);
      parsed = opt.seen = value.ec == std::errc{} && value.ptr == end;
    }
    if (!parsed || (packet && options[0].seen)) {
      std::fprintf(stderr, "Expected each known key once as key=integer. Check argument %d.\n", i);
      return 64;
    }
  }
  const Report report = packet ? checkPacket(s, applicationBytes > 0 ? applicationBytes : 0)
                               : check(s);
  if (packet && applicationBytes > 0 && applicationBytes <= int32_t(maxFrameSize - headerSize))
    s.payloadBytes = applicationBytes + int32_t(headerSize);
  const int result = report.has(Level::error) ? 2 : report.has(Level::unsupported) ? 3 : 0;
  std::printf(R"({"offline":true,"status":"%s","settings":{)",
              result == 2 ? "error" : result == 3 ? "unsupported" : "verification_required");
  if (packet) std::printf(R"("applicationBytes":%ld,)", long(applicationBytes));
  bool first = true;
  for (const auto &opt : options) {
    std::printf(R"(%s"%s":%ld)", first ? "" : ",", opt.key, long(s.*opt.field));
    first = false;
  }
  std::printf(R"(,"persistAirtime":%d)", int(s.persistAirtime));
  std::printf(R"(,"tenfoldPause":%d},"requiredPauseUs":%lu)", int(s.tenfoldPause),
              (unsigned long)report.requiredPauseUs);
  std::printf(R"(,"timeoutTicks":%lu,"reservedUs":%lu,)",
              (unsigned long)report.timeoutTicks, (unsigned long)report.reservedUs);
  std::printf(R"("airtimeUs":%lu,"minPauseUs":%lu,"hourlyUs":%llu,"issues":[)",
              (unsigned long)report.airtimeUs, (unsigned long)report.minPauseUs,
              (unsigned long long)report.hourlyUs);
  first = true;
  for (unsigned i = 0; i < unsigned(Issue::count); ++i) {
    const Issue issue = Issue(i);
    if (!report.has(issue)) continue;
    const char *severity = level(issue) == Level::error ? "error" :
                           level(issue) == Level::unsupported ? "unsupported" : "verify";
    // All strings come from the library's fixed, tested ASCII message table.
    std::printf(R"(%s{"level":"%s","code":"%s","message":"%s"})",
                first ? "" : ",", severity, code(issue), message(issue));
    first = false;
  }
  std::puts("]}");
  return result;
}
