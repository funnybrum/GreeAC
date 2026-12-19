#pragma once

class TempSensor {
    public:
        void begin();
        void loop();
        float getBoardTemperature_C() const;
};
