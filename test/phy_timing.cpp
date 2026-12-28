// Cross-check the reviewed plan against the pinned RadioLib SX1262 implementation, no bus.
#include <RadioLib.h>
#include <WioSX1262JP.h>
#include <cassert>
#include <cstdio>
#include <initializer_list>
int main() {
  SX1262 radio(nullptr);
  int checked = 0, admitted = 0;
  for (int bw : {125, 250}) for (int dwell : {128, 5000})
    for (int sf = 7; sf <= 12; ++sf) for (int cr = 5; cr <= 8; ++cr)
    for (int preamble : {8, 10, 15, 31, 47, 100, 300}) {
      WioSX1262JP::Settings s;
      s.bandwidthKHz = bw;
      s.frequencyKHz = bw == 125 ? 923200 : 923300;
      s.senseWidthKHz = bw == 125 ? 200 : 400;
      s.senseUs = dwell;
      s.sf = sf;
      s.codingRate = cr;
      s.preamble = preamble;
      DataRate_t dr = {};
      dr.lora = {uint8_t(sf), float(bw), uint8_t(cr)};
      PacketConfig_t pc = {};
      pc.lora = {uint16_t(preamble), false, true, (1 << sf) >= 16 * bw};
      for (size_t length = 1; length <= 255; ++length) {
        auto plan = WioSX1262JP::planUplink(s, length);
        const auto actual = radio.calculateTimeOnAir(RADIOLIB_MODEM_LORA,dr,pc,length);
        assert(actual == plan.airtimeUs);
        ++checked;
        if (!plan.has(WioSX1262JP::Level::error) && !plan.has(WioSX1262JP::Level::unsupported)) ++admitted;
      }
    }
  printf("RadioLib 7.7.1 PHY timing compared: %d, within planned limits: %d\n", checked, admitted);
}
