#pragma once

#include "PowerSensor.h"

class PowerSensor : public PowerSensorBase {
    public:
        void begin();
        void loop();

        float getEnergy_Wh() const;
        float getVoltage_V() override;
        float getPower_W() override;

    private:
        bool readMeasurements();

        uint32_t lastRequest = 0;
        uint32_t lastReading = 0;
        float energyWh = 0.0f;
};
