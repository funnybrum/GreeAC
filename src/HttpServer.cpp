#include "PowerMonitor.h"
#include "GreeAc.h"
#include "HttpServer.h"
#include "WebPages.h"

char buffer[4096];

namespace {
template <typename Enum>
std::optional<Enum> parseName(const String& name, Enum first, Enum last, const char* (*nameOf)(Enum)) {
    for (int code = static_cast<int>(first); code <= static_cast<int>(last); ++code) {
        const auto value = static_cast<Enum>(code);
        if (name == String(nameOf(value))) {
            return value;
        }
    }
    return std::nullopt;
}

std::optional<int> parseNumber(const String& text, int min, int max) {
    if (text.length() == 0 || text.length() > 2) {
        return std::nullopt;
    }
    int number = 0;
    for (size_t i = 0; i < text.length(); ++i) {
        const char digit = text[i];
        if (digit < '0' || digit > '9') {
            return std::nullopt;
        }
        number = number * 10 + digit - '0';
    }
    return number >= min && number <= max ? std::optional<int>(number) : std::nullopt;
}

template <typename Enum>
std::optional<Enum> parsePosition(const String& text, Enum last) {
    if (const auto position = parseNumber(text, 0, static_cast<int>(last))) {
        return static_cast<Enum>(*position);
    }
    return std::nullopt;
}

template <typename T>
bool readField(std::optional<T>& field, std::optional<T> value) {
    if (field || !value) {
        return false;
    }
    field = value;
    return true;
}

struct AcSettings {
    std::optional<GreeAc::Power> power;
    std::optional<GreeAc::Mode> mode;
    std::optional<int> setpoint;
    std::optional<GreeAc::FanSpeed> fan;
    std::optional<GreeAc::HorizontalVane> horizontalVane;
    std::optional<GreeAc::VerticalVane> verticalVane;

    bool read(const String& key, const String& value) {
        using Power = GreeAc::Power;
        using Fan = GreeAc::FanSpeed;
        if (key == String("power")) {
            return readField(power, parseName(value, Power::Off, Power::On, GreeAc::powerToString));
        }
        if (key == String("mode")) {
            return readField(mode, GreeAc::modeFromString({value.c_str(), value.length()}));
        }
        if (key == String("setpoint")) {
            return readField(setpoint, parseNumber(value, GreeAc::minSetpointC, GreeAc::maxSetpointC));
        }
        if (key == String("fan")) {
            return readField(fan, parseName(value, Fan::Auto, Fan::High, GreeAc::fanToString));
        }
        if (key == String("horizontal_vane")) {
            return readField(horizontalVane, parsePosition(value, GreeAc::HorizontalVane::Right));
        }
        if (key == String("vertical_vane")) {
            return readField(verticalVane, parsePosition(value, GreeAc::VerticalVane::BottomSwing));
        }
        return false;
    }

    void apply() const {
        if (power) ac.setPower(*power);
        if (mode) ac.setMode(*mode);
        if (setpoint) ac.setSetpointC(*setpoint);
        if (fan) ac.setFan(*fan);
        if (horizontalVane) ac.setHorizontalVane(*horizontalVane);
        if (verticalVane) ac.setVerticalVane(*verticalVane);
    }
};

std::optional<AcSettings> parseAcSettings(const WebServer& request) {
    const int count = request.args();
    AcSettings settings;
    for (int i = 0; i < count; ++i) {
        if (!settings.read(request.argName(i), request.arg(i))) {
            return std::nullopt;
        }
    }
    return settings;
}

template <typename Enum, std::size_t N>
const char* jsonName(std::optional<Enum> value, const char* (*nameOf)(Enum), char (&text)[N]) {
    const char* name = value ? nameOf(*value) : nullptr;
    if (!name) {
        return "null";
    }
    snprintf(text, sizeof(text), "\"%s\"", name);
    return text;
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

HttpServer::HttpServer(Logger* logger, NetworkSettings* networkSettings)
    :WebServerBase(networkSettings, logger) {
}

void HttpServer::registerHandlers() {
    server->on("/", std::bind(&HttpServer::handle_root, this));
    server->on("/settings", std::bind(&HttpServer::handle_settings, this));
    server->on("/get", std::bind(&HttpServer::handle_get, this));
    server->on("/set", HTTP_GET, std::bind(&HttpServer::handle_set, this));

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
    char power[8];
    char mode[8];
    char setpoint[16];
    char fan[16];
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
        jsonName(ac.getPower(), GreeAc::powerToString, power),
        jsonName(ac.getMode(), GreeAc::modeToString, mode),
        jsonNumber(ac.getSetpointC(), setpoint),
        jsonName(ac.getFan(), GreeAc::fanToString, fan),
        jsonNumber(ac.getHorizontalVane(), horizontalVane),
        jsonNumber(ac.getVerticalVane(), verticalVane));
    server->send(200, "application/json", response);
}

void HttpServer::handle_set() {
    server->sendHeader("Cache-Control", "no-store");
    const auto settings = parseAcSettings(*server);
    if (!settings) {
        server->send(400);
        return;
    }
    if (server->args() > 0) {
        relay.on();
        settings->apply();
    }
    server->send(202);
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
