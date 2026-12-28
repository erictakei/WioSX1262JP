// Receive variable-length frames without displaying their contents or sending replies.
#include <WioSX1262JP.h>

int16_t status;
uint32_t lastAttempt;
constexpr uint32_t retryMs = 5000;

void startReceiver() {
  lastAttempt = millis();
  status = WioSX1262JP::Receiver::begin();
  Serial.printf("RX init %d\n", int(status));
}

void setup() {
  Serial.begin(115200);
  startReceiver();
}

void loop() {
  using namespace WioSX1262JP;
  if (status) {
    if (millis() - lastAttempt >= retryMs) startReceiver();
    delay(5);
    return;
  }
  Frame packet;
  const Result result = Receiver::poll(packet);
  if (result.event == Event::received) {
    Serial.printf("RX %u bytes", unsigned(packet.length));
    if (packet.metricsValid)
      Serial.printf(" RSSI %.1f dBm SNR %.2f dB", packet.rssiDbm, packet.snrDb);
    Serial.println();
  } else if (result.event == Event::fault) {
    status = result.error;
    lastAttempt = millis();
    Serial.printf("RX error %d\n", int(status));
  } else if (result.event == Event::rejected) {
    Serial.println("RX rejected");
  }
  delay(1);
}
