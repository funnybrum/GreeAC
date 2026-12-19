#include "PowerMonitor.h"

#ifdef SHELLY_1PM_GEN4

void TempSensor::begin() {
    analogSetPinAttenuation(BOARD_NTC_PIN, ADC_11db);
}

void TempSensor::loop() {
}

float TempSensor::getBoardTemperature_C() const {
    constexpr float SUPPLY_MV = 3300.0f;
    constexpr float ADC_LIMIT_MV = 2500.0f;
    constexpr float NTC_BETA = 3350.0f;
    constexpr float REFERENCE_K = 298.15f;
    const float millivolts = analogReadMilliVolts(BOARD_NTC_PIN);
    if (millivolts <= 0.0f || millivolts >= ADC_LIMIT_MV) {
        return 0.0f;
    }

    // The divider resistor and the NTC at 25 C are both nominally 10 kΩ.
    const float resistanceRatio = millivolts / (SUPPLY_MV - millivolts);
    return 1.0f / (1.0f / REFERENCE_K + logf(resistanceRatio) / NTC_BETA) - 273.15f;
}

#endif
