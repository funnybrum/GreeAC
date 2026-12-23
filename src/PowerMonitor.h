#ifndef _POWER_MONITOR_H_
#define _POWER_MONITOR_H_

#define HTTP_PORT 80
#define HOSTNAME "gree-ac"

#define LOG_SIZE 1024

#define AUTO_OFF_MAX_POWER_W 80.0f
#define AUTO_OFF_TIMEOUT_MS (3600UL * 1000)

#include <esp32-base.h>

#include "LED.h"
#include "Relay.h"
#include "PowerSensor.h"
#include "TempSensor.h"
#include "DataCollector.h"
#include "GreeAc.h"
#include "Settings.h"

#define LED_PIN       11
#define RELAY_PIN     4
#define METER_RX_PIN  7
#define METER_TX_PIN  6
#define BOARD_NTC_PIN 3
#define MODEL_NAME "Shelly 1PM Gen4"

extern Logger logger;
extern Settings settings;
extern WiFiManager wifi;
extern DataCollector telemetryCollector;

extern PowerSensor powerSensor;
extern TempSensor tempSensor;
extern LED led;
extern Relay relay;
extern GreeAc ac;

#endif
