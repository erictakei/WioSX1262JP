// Try to send hello as soon as allowed, then once a minute.
#include <WioSX1262JP.h>

void setup() {
  Serial.begin(115200);
  // Choose one Network ID for your project. Use it on both boards.
  LoRaJP.setNetworkId(1234);
  // Choose a different Device ID for each board in that project.
  LoRaJP.setDeviceId(1);

  // RAM + RTC loses history on power loss. For NVS recovery enable this
  // before begin(). Missing history then requires one quiet hour.
  // LoRaJP.setAirtimePersistence(true);
  if (!LoRaJP.begin()) {
    Serial.println("Radio init failed");
    return;
  }

  // 60 seconds in milliseconds. The first attempt skips this interval.
  // After each attempt, even a busy channel, wait a minute before trying again.
  if (!LoRaJP.setSendIntervalMs(60 * 1000)) Serial.println("Invalid interval");
}

void loop() {
  // Call sendIfReady() every time loop() runs. "Ready" means it is time to try.
  // While the timer is running, it returns false immediately and queues nothing.
  // When ready, it checks the channel and sends this text only if allowed.
  // A true result confirms local transmission. Delivery is unconfirmed.
  if (LoRaJP.sendIfReady("hello")) Serial.println("TxDone");
  delay(10);  // Pause 10 ms between checks. The send interval is set above.
}
