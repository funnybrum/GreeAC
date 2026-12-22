#include "PowerMonitor.h"
#include "AutoOff.h"

void AutoOff::begin() {
    lowPowerTimerActive = false;
}

void AutoOff::loop() {
    const bool belowLimit = powerSensor.getPower_W() < AUTO_OFF_MAX_POWER_W;
    if (!relay.isOn() || !belowLimit) {
        lowPowerTimerActive = false;
        return;
    }

    const uint32_t now = millis();
    if (!lowPowerTimerActive) {
        lowPowerSince = now;
        lowPowerTimerActive = true;
    } else if (now - lowPowerSince > AUTO_OFF_TIMEOUT_MS) {
        relay.off();
        lowPowerTimerActive = false;
    }
}
