#include "PowerMonitor.h"

void Relay::begin() {
    pinMode(RELAY_PIN, OUTPUT);
    on();
}

void Relay::on() {
    if (outputOn) {
        return;
    }
    digitalWrite(RELAY_PIN, HIGH);
    turnedOnAtMs = millis();
    outputOn = true;
}

void Relay::off() {
    digitalWrite(RELAY_PIN, LOW);
    outputOn = false;
}

long Relay::getOnSeconds() const {
    if (!outputOn) {
        return 0;
    }

    return (millis() - turnedOnAtMs) / 1000;
}
