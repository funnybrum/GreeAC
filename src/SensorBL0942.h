#pragma once

#include "PowerSensor.h"

class PowerSensor : public PowerSensorBase {
    public:
        void begin();
        void loop();

        float getEnergy_kWh() const;
        float getFrequency_Hz() const;

    private:
        bool readMeasurements();

        uint32_t lastRequest = 0;
        uint32_t lastReading = 0;
        float energyKWh = 0.0f;
        uint16_t linePeriod = 0;
};
