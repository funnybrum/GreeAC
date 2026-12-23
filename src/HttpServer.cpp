#include "PowerMonitor.h"
#include "GreeAc.h"
#include "HttpServer.h"
#include "WebPages.h"

char buffer[4096];

namespace {
const char* jsonName(std::optional<GreeAc::Power> power) {
    if (!power) {
        return "null";
    }
    return *power == GreeAc::Power::On ? "\"on\"" : "\"off\"";
}

const char* jsonName(std::optional<GreeAc::Mode> mode) {
    if (mode) {
        switch (*mode) {
            case GreeAc::Mode::Auto: return "\"auto\"";
            case GreeAc::Mode::Cool: return "\"cool\"";
            case GreeAc::Mode::Dry: return "\"dry\"";
            case GreeAc::Mode::FanOnly: return "\"fan\"";
            case GreeAc::Mode::Heat: return "\"heat\"";
        }
    }
    return "null";
}

const char* jsonName(std::optional<GreeAc::FanSpeed> speed) {
    if (speed) {
        switch (*speed) {
            case GreeAc::FanSpeed::Auto: return "\"auto\"";
            case GreeAc::FanSpeed::Low: return "\"low\"";
            case GreeAc::FanSpeed::MediumLow: return "\"medium-low\"";
            case GreeAc::FanSpeed::Medium: return "\"medium\"";
            case GreeAc::FanSpeed::MediumHigh: return "\"medium-high\"";
            case GreeAc::FanSpeed::High: return "\"high\"";
        }
    }
    return "null";
}

template <typename T>
const char* jsonNumber(std::optional<T> value, char (&number)[16]) {
    if (!value) {
        return "null";
    }
    snprintf(number, sizeof(number), "%d", static_cast<int>(*value));
    return number;
}
}

HttpServer::HttpServer(Logger* logger, NetworkSettings* networkSettings, const GreeAc& ac)
    :WebServerBase(networkSettings, logger), ac(ac) {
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
    char response[512];
    char setpoint[16];
    char horizontalVane[16];
    char verticalVane[16];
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
        relay.isOn() ? "on" : "off",
        jsonName(ac.getPower()),
        jsonName(ac.getMode()),
        jsonNumber(ac.getSetpointC(), setpoint),
        jsonName(ac.getFan()),
        jsonNumber(ac.getHorizontalVane(), horizontalVane),
        jsonNumber(ac.getVerticalVane(), verticalVane));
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
    logger->log("/on");
    server->send(200);
    relay.on();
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
