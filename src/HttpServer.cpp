#include "PowerMonitor.h"
#include "HttpServer.h"
#include "WebPages.h"

char buffer[4096];

HttpServer::HttpServer(Logger* logger, NetworkSettings* networkSettings)
    :WebServerBase(networkSettings, logger) {
}

void HttpServer::registerHandlers() {
    server->on("/", std::bind(&HttpServer::handle_root, this));
    server->on("/settings", std::bind(&HttpServer::handle_settings, this));
    server->on("/get", std::bind(&HttpServer::handle_get, this));

    server->on("/on", std::bind(&HttpServer::handle_on, this));
    server->on("/off", std::bind(&HttpServer::handle_off, this));
    server->on("/blink", std::bind(&HttpServer::handle_blink, this));
}

void HttpServer::handle_root() {
    server->sendHeader("Location","/settings");
    server->send(303);
}

void HttpServer::handle_get() {
    char response[384];
    snprintf(
        response,
        sizeof(response),
        GET_JSON,
        powerSensor.getVoltage_V(),
        powerSensor.getCurrent_A(),
        powerSensor.getPower_W(),
        powerSensor.getPowerFactor(),
        powerSensor.getEnergy_Wh(),
        tempSensor.getBoardTemperature_C(),
        relay.isOn() ? "on" : "off");
    server->send(200, "application/json", response);
}

void HttpServer::handle_settings() {
    wifi.parse_config_params(this);
    telemetryCollector.parse_config_params(this);
    powerSensor.parse_config_params(this);

    char network_settings[sizeof(NETWORK_CONFIG_PAGE) + sizeof(NetworkSettings)];
    wifi.get_config_page(network_settings);

    char influxdb_settings[strlen_P(INFLUXDB_CONFIG_PAGE) + 96];
    telemetryCollector.get_config_page(influxdb_settings);

    char power_sensor_settings[sizeof(POWER_SENSOR_CONFIG_PAGE) + 3 * 48];
    powerSensor.get_config_page(power_sensor_settings);

    sprintf_P(
        buffer,
        CONFIG_PAGE,
        MODEL_NAME,
        network_settings,
        influxdb_settings,
        power_sensor_settings);
    server->send(200, "text/html", buffer);
}

void HttpServer::handle_on() {
    uint16_t duration = 0;
    if (server->args() == 1 && server->argName(0).equals("duration")) {
        duration = atoi(server->arg(0).c_str());
    }
    logger->log("/on");
    server->send(200);
    relay.on(duration);
}

void HttpServer::handle_off() {
    logger->log("/off");
    server->send(200);
    relay.off();
}

void HttpServer::handle_blink() {
    server->send(200);
    led.blink();
}
