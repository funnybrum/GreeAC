#pragma once

#include "SettingsBase.h"
#include "WiFiManager.h"
#include "InfluxDBCollector.h"
#include "PowerSensor.h"


struct SettingsData {
    NetworkSettings network;
    InfluxDBCollectorSettings influxDB;
    PowerSensorSettings sensor;
};

class Settings: public SettingsBase<SettingsData> {
    public:
        Settings();
        SettingsData* getSettings();

    protected:
        void initializeSettings();

    private:
        SettingsData settingsData;
};

