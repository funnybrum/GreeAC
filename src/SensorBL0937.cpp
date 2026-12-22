#include "PowerMonitor.h"

#if defined(KOOGEEK_P1EU) || defined(KOOGEEK_P1EU_V23)

HLW8012 PowerSensor::bl0937 = HLW8012();

void PowerSensor::begin() {
    PowerSensorBase::begin();

    bl0937.begin(CF_PIN, CF1_PIN, SEL_PIN, LOW);
    bl0937.setResistors(0.001, 2350000, 1000);
    bl0937.setPowerMultiplier(3414290);
    bl0937.setCurrentMultiplier(25740);
    bl0937.setVoltageMultiplier(313400);

    attachInterrupt(digitalPinToInterrupt(CF_PIN), cfInterrupt, FALLING);
    attachInterrupt(digitalPinToInterrupt(CF1_PIN), cf1Interrupt, FALLING);
    lastSwitch = 0;
}

void PowerSensor::loop() {
    if (millis() - lastSwitch > 1000) {
        const long samplePower = bl0937.getActivePower();
        const long sampleVoltage = bl0937.getVoltage();
        const long sampleCurrent = bl0937.getCurrent() * 1000;
        addSample(sampleVoltage, sampleCurrent, samplePower);
        lastSwitch = millis();
    }
}

void ICACHE_RAM_ATTR PowerSensor::cfInterrupt() {
    bl0937.cf_interrupt();
}

void ICACHE_RAM_ATTR PowerSensor::cf1Interrupt() {
    bl0937.cf1_interrupt();
}

#endif