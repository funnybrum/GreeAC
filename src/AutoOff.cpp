#include "PowerMonitor.h"
#include "AutoOff.h"

void AutoOff::loop() {
    if (!relay.isOn() || ac.getPower() == GreeAc::Power::On) {
        timerStartedAt = 0;
        return;
    }

    if (timerStartedAt == 0) {
        timerStartedAt = millis();
    }

    if (millis() - timerStartedAt >= AUTO_OFF_TIMEOUT_MS) {
        relay.off();
    }
}
