#include "PowerMonitor.h"
#include "AutoOff.h"
#include "GreeAc.h"
#include "HttpServer.h"

Logger logger = Logger(false);
Settings settings = Settings();
WiFiManager wifi = WiFiManager(&logger, &settings.getSettings()->network);
DataCollector telemetryCollector = DataCollector();

PowerSensor powerSensor = PowerSensor();
TempSensor tempSensor = TempSensor();
Relay relay = Relay();
GreeAc ac(relay, logger);
HttpServer httpServer(&logger, &settings.getSettings()->network);
LED led = LED();
AutoOff autoOff = AutoOff();

void setup()
{
    logger.begin();
    settings.begin();
    wifi.begin();
    telemetryCollector.begin();
    httpServer.begin();

    powerSensor.begin();
    tempSensor.begin();
    led.begin();
    relay.begin();

    wifi.connect();
}

void loop() {
    settings.loop();
    wifi.loop();
    telemetryCollector.loop();
    powerSensor.loop();
    tempSensor.loop();
    led.loop();
    ac.loop();
    httpServer.loop();
    autoOff.loop();

    delay(100);
}
