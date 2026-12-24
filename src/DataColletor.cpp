#include "PowerMonitor.h"
#include "DataCollector.h"

DataCollector::DataCollector():
    InfluxDBCollector(&logger,
                      NULL,
                      &settings.getSettings()->influxDB,
                      &settings.getSettings()->network) {
}

bool DataCollector::shouldCollect() {
    return true;
}

void DataCollector::collectData() {
    // Reduce telemetry 10x times when the AC is off.
    if (!relay.isOn() && idleCalls < 9) {
        idleCalls++;
        return;
    }
    idleCalls = 0;

    this->append("power", powerSensor.getPower_W(), 1);
}

bool DataCollector::shouldPush() {
    return false;
}   

void DataCollector::onPush() {
}