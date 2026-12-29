// Listen for packets and show their size and signal strength. Never send a reply.
#include <WioSX1262JP.h>
bool listening = false;

void setup() {
  Serial.begin(115200);
}

void loop() {
  if (!listening) listening = WioSX1262JP::Receiver::begin() == 0;
  if (!listening) {
    Serial.println("Receiver unavailable. Trying again in 5 seconds.");
    delay(5000);
    return;
  }
  WioSX1262JP::Frame packet;
  WioSX1262JP::Result result = WioSX1262JP::Receiver::poll(packet);
  if (result.event == WioSX1262JP::Event::received) {
    Serial.printf("Received %u bytes\n", unsigned(packet.length));
    if (packet.metricsValid) Serial.printf("RSSI %.1f dBm, SNR %.2f dB\n", packet.rssiDbm, packet.snrDb);
  }
  if (result.event == WioSX1262JP::Event::fault) listening = false;
  delay(1);
}
