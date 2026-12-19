#include "PowerMonitor.h"
#include "AutoOff.h"
#include "HttpServer.h"

Logger logger = Logger(false);
Settings settings = Settings();
WiFiManager wifi = WiFiManager(&logger, &settings.getSettings()->network);
DataCollector telemetryCollector = DataCollector();
HttpServer httpServer(&logger, &settings.getSettings()->network);

PowerSensor powerSensor = PowerSensor();
TempSensor tempSensor = TempSensor();
Relay relay = Relay();
LED led = LED();
Button button = Button();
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
    button.begin();
    autoOff.begin();

    wifi.connect();
}

void loop() {
    settings.loop();
    wifi.loop();
    telemetryCollector.loop();
    httpServer.loop();

    powerSensor.loop();
    tempSensor.loop();
    autoOff.loop();
    led.loop();
    relay.loop();
    button.loop();

    delay(100);
}
