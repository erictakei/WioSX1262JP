// Status every minute plus unscheduled alerts. Both use one airtime budget.
// Check docs/japan-giteki.md and attach the supplied antenna before running.
#include <WioSX1262JP.h>

bool ready = false;
bool alertPending = false;

void setup() {
  Serial.begin(115200);
  LoRaJP.setNetworkId(1234);
  LoRaJP.setDeviceId(4);
  // Enable to recover airtime after power loss. Missing history then requires
  // one quiet hour. The default tracks only RAM and valid deep-sleep history.
  // LoRaJP.setAirtimePersistence(true);
  ready = LoRaJP.begin() && LoRaJP.setSendIntervalMs(60 * 1000);
  if (!ready) Serial.println("Radio or timer init failed");
}

void loop() {
  using WioSX1262JP::TxState;
  delay(10);
  if (!ready) return;

  // A '!' on Serial simulates a sensor alarm. Merge repeated pending alerts.
  if (Serial.available() && Serial.read() == '!') alertPending = true;
  if (!alertPending) {
    // Try the first status as soon as allowed, then once per minute.
    if (LoRaJP.sendIfReady("status")) Serial.println("Status sent");
    return;
  }

  // An alert has priority. It leaves the status timer running.
  const auto tx = LoRaJP.send("alarm");
  if (tx.state == TxState::wait) return;  // Keep the event through a quiet period.
  alertPending = false;  // Drop blocked alerts here. Never retry a possible TX.

  if (tx.state == TxState::fault) {
    ready = false;
    Serial.printf("Radio fault %d\n", int(tx.error));
  } else if (tx.state == TxState::budget) {
    Serial.println("Packet exceeds remaining hourly airtime");
  } else if (tx.state == TxState::sent) {
    Serial.println("TxDone");
  } else {
    Serial.println("Skipped this message");
  }
}
