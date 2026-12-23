#include "PowerMonitor.h"
#include "GreeAc.h"

#include <cJSON.h>
#include <mbedtls/aes.h>
#include <mbedtls/base64.h>
#include <mbedtls/gcm.h>
#include <algorithm>
#include <cstring>
#include <memory>

namespace {

// Values specified for this installation in the Gree Airy 18 LAN profile.
const IPAddress moduleAddress(192, 168, 1, 215);
constexpr uint16_t modulePort = 7000;
constexpr unsigned char discoveryKeyV1[] = "a3K8Bx%2r8Y7#xDh";
constexpr unsigned char bootstrapKey[] = "{yxAHAY_Lm6pbC/<";
constexpr unsigned char nonce[] = {0x54, 0x40, 0x78, 0x44, 0x49, 0x67, 0x5a, 0x51, 0x6c, 0x5e, 0x63, 0x13};
constexpr unsigned char additionalData[] = "qualcomm-test";
constexpr size_t tagSize = 16;
constexpr uint32_t pollIntervalMs = 10000;
constexpr uint32_t replyTimeoutMs = 1000;
constexpr long startupSeconds = 10;
constexpr size_t maxPacketSize = 1024;
constexpr size_t maxPlaintextSize = 768;

using Json = std::unique_ptr<cJSON, decltype(&cJSON_Delete)>;

Json parseObject(const char* text, size_t length) {
    Json object(cJSON_ParseWithLengthOpts(text, length + 1, nullptr, true), cJSON_Delete);
    if (!cJSON_IsObject(object.get())) {
        object.reset();
    }
    return object;
}

Json decryptDiscoveryV1(const cJSON* envelope) {
    Json empty(nullptr, cJSON_Delete);
    const char* encoded = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(envelope, "pack"));
    if (!encoded) {
        return empty;
    }

    constexpr size_t blockSize = 16;
    unsigned char ciphertext[maxPlaintextSize];
    size_t size = 0;
    if (mbedtls_base64_decode(ciphertext, sizeof(ciphertext), &size,
                             reinterpret_cast<const unsigned char*>(encoded), strlen(encoded)) != 0 ||
        size == 0 || size % blockSize != 0) {
        return empty;
    }

    unsigned char plaintext[maxPlaintextSize + 1];
    mbedtls_aes_context context;
    mbedtls_aes_init(&context);
    int result = mbedtls_aes_setkey_dec(&context, discoveryKeyV1, 128);
    for (size_t offset = 0; result == 0 && offset < size; offset += blockSize) {
        result = mbedtls_aes_crypt_ecb(&context, MBEDTLS_AES_DECRYPT, ciphertext + offset, plaintext + offset);
    }
    mbedtls_aes_free(&context);
    if (result != 0) {
        return empty;
    }

    const unsigned char padding = plaintext[size - 1];
    if (padding == 0 || padding > blockSize ||
        !std::all_of(plaintext + size - padding, plaintext + size,
                     [padding](unsigned char value) { return value == padding; })) {
        return empty;
    }
    const size_t length = size - padding;
    if (memchr(plaintext, '\0', length)) {
        return empty;
    }
    plaintext[length] = '\0';
    return parseObject(reinterpret_cast<const char*>(plaintext), length);
}

Json decryptReply(const cJSON* envelope, const unsigned char* key) {
    Json empty(nullptr, cJSON_Delete);
    const char* encoded = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(envelope, "pack"));
    const char* encodedTag = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(envelope, "tag"));
    if (!encoded || !encodedTag) {
        return empty;
    }

    unsigned char ciphertext[maxPlaintextSize];
    unsigned char tag[tagSize];
    size_t ciphertextSize = 0;
    size_t decodedTagSize = 0;
    if (mbedtls_base64_decode(ciphertext, sizeof(ciphertext), &ciphertextSize,
                             reinterpret_cast<const unsigned char*>(encoded), strlen(encoded)) != 0 ||
        mbedtls_base64_decode(tag, sizeof(tag), &decodedTagSize,
                             reinterpret_cast<const unsigned char*>(encodedTag), strlen(encodedTag)) != 0 ||
        ciphertextSize == 0 || decodedTagSize != sizeof(tag)) {
        return empty;
    }

    unsigned char plaintext[maxPlaintextSize + 1];
    mbedtls_gcm_context context;
    mbedtls_gcm_init(&context);
    const bool authenticated = mbedtls_gcm_setkey(&context, MBEDTLS_CIPHER_ID_AES, key, 128) == 0 &&
        mbedtls_gcm_auth_decrypt(&context, ciphertextSize, nonce, sizeof(nonce),
                                 additionalData, sizeof(additionalData) - 1, tag, sizeof(tag),
                                 ciphertext, plaintext) == 0;
    mbedtls_gcm_free(&context);
    if (!authenticated || memchr(plaintext, '\0', ciphertextSize)) {
        return empty;
    }
    plaintext[ciphertextSize] = '\0';
    return parseObject(reinterpret_cast<const char*>(plaintext), ciphertextSize);
}

bool sendPacket(WiFiUDP& udp, const char* packet, size_t length) {
    return udp.beginPacket(moduleAddress, modulePort) == 1 &&
        udp.write(reinterpret_cast<const unsigned char*>(packet), length) == length &&
        udp.endPacket() == 1;
}

bool sendPacked(WiFiUDP& udp, const char* moduleMac, const char* payload, int bind, const unsigned char* key) {
    unsigned char ciphertext[160];
    unsigned char tag[tagSize];
    const size_t payloadSize = strlen(payload);
    if (payloadSize >= sizeof(ciphertext)) {
        return false;
    }

    mbedtls_gcm_context context;
    mbedtls_gcm_init(&context);
    const bool encrypted = mbedtls_gcm_setkey(&context, MBEDTLS_CIPHER_ID_AES, key, 128) == 0 &&
        mbedtls_gcm_crypt_and_tag(&context, MBEDTLS_GCM_ENCRYPT, payloadSize, nonce, sizeof(nonce),
                                  additionalData, sizeof(additionalData) - 1,
                                  reinterpret_cast<const unsigned char*>(payload), ciphertext,
                                  sizeof(tag), tag) == 0;
    mbedtls_gcm_free(&context);
    if (!encrypted) {
        return false;
    }

    unsigned char encoded[4 * ((sizeof(ciphertext) + 2) / 3) + 1];
    unsigned char encodedTag[4 * ((sizeof(tag) + 2) / 3) + 1];
    size_t encodedSize = 0;
    size_t encodedTagSize = 0;
    if (mbedtls_base64_encode(encoded, sizeof(encoded), &encodedSize, ciphertext, payloadSize) != 0 ||
        mbedtls_base64_encode(encodedTag, sizeof(encodedTag), &encodedTagSize, tag, sizeof(tag)) != 0) {
        return false;
    }

    char envelope[320];
    const int length = snprintf(envelope, sizeof(envelope),
        R"({"t":"pack","i":%d,"uid":0,"cid":"app","tcid":"%s","pack":"%s","tag":"%s"})",
        bind, moduleMac, reinterpret_cast<const char*>(encoded), reinterpret_cast<const char*>(encodedTag));
    return length > 0 && static_cast<size_t>(length) < sizeof(envelope) && sendPacket(udp, envelope, length);
}

const char* discoveryMac(const cJSON* payload) {
    const char* mac = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(payload, "mac"));
    if (!mac || !*mac) {
        mac = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(payload, "cid"));
    }
    return mac;
}

bool successResult(const cJSON* payload) {
    const cJSON* result = cJSON_GetObjectItemCaseSensitive(payload, "r");
    return !result || (cJSON_IsNumber(result) && result->valuedouble == 200);
}

template <typename Enum>
std::optional<Enum> decodeEnum(int value, Enum first, Enum last) {
    if (value < static_cast<int>(first) || value > static_cast<int>(last)) {
        return std::nullopt;
    }
    return static_cast<Enum>(value);
}

} // namespace

GreeAc::GreeAc(const Relay& relay, Logger& logger) : relay(relay), logger(logger) {
}

const char* GreeAc::powerToString(Power power) {
    switch (power) {
        case Power::Off: return "off";
        case Power::On: return "on";
    }
    return nullptr;
}

const char* GreeAc::modeToString(Mode mode) {
    switch (mode) {
        case Mode::Auto: return "auto";
        case Mode::Cool: return "cool";
        case Mode::Dry: return "dry";
        case Mode::FanOnly: return "fan";
        case Mode::Heat: return "heat";
    }
    return nullptr;
}

const char* GreeAc::fanToString(FanSpeed speed) {
    switch (speed) {
        case FanSpeed::Auto: return "auto";
        case FanSpeed::Low: return "low";
        case FanSpeed::MediumLow: return "medium-low";
        case FanSpeed::Medium: return "medium";
        case FanSpeed::MediumHigh: return "medium-high";
        case FanSpeed::High: return "high";
    }
    return nullptr;
}

const char* GreeAc::horizontalVaneToString(HorizontalVane position) {
    switch (position) {
        case HorizontalVane::Default: return "default";
        case HorizontalVane::FullSwing: return "full-swing";
        case HorizontalVane::Left: return "left";
        case HorizontalVane::CenterLeft: return "center-left";
        case HorizontalVane::Center: return "center";
        case HorizontalVane::CenterRight: return "center-right";
        case HorizontalVane::Right: return "right";
    }
    return nullptr;
}

const char* GreeAc::verticalVaneToString(VerticalVane position) {
    switch (position) {
        case VerticalVane::Default: return "default";
        case VerticalVane::FullSwing: return "full-swing";
        case VerticalVane::Top: return "top";
        case VerticalVane::Upper: return "upper";
        case VerticalVane::Middle: return "middle";
        case VerticalVane::Lower: return "lower";
        case VerticalVane::Bottom: return "bottom";
        case VerticalVane::TopSwing: return "top-swing";
        case VerticalVane::UpperSwing: return "upper-swing";
        case VerticalVane::MiddleSwing: return "middle-swing";
        case VerticalVane::LowerSwing: return "lower-swing";
        case VerticalVane::BottomSwing: return "bottom-swing";
    }
    return nullptr;
}

void GreeAc::setPower(Power power) {
    if (const char* name = powerToString(power)) {
        pending.power = power;
        updatePending = true;
        logger.log("Setting AC power to %s", name);
    }
}

void GreeAc::setMode(Mode mode) {
    if (const char* name = modeToString(mode)) {
        pending.mode = mode;
        updatePending = true;
        logger.log("Setting mode to %s", name);
    }
}

void GreeAc::setSetpointC(int setpoint) {
    if (setpoint >= minSetpointC && setpoint <= maxSetpointC) {
        pending.setpointC = setpoint;
        updatePending = true;
        logger.log("Setting target temperature to %d C", setpoint);
    }
}

void GreeAc::setFan(FanSpeed speed) {
    if (const char* name = fanToString(speed)) {
        pending.fan = speed;
        updatePending = true;
        logger.log("Setting fan speed to %s", name);
    }
}

void GreeAc::setHorizontalVane(HorizontalVane position) {
    const int value = static_cast<int>(position);
    if (decodeEnum(value, HorizontalVane::Default, HorizontalVane::Right)) {
        pending.horizontalVane = position;
        updatePending = true;
        logger.log("Setting horizontal vane to %d", value);
    }
}

void GreeAc::setVerticalVane(VerticalVane position) {
    const int value = static_cast<int>(position);
    if (decodeEnum(value, VerticalVane::Default, VerticalVane::BottomSwing)) {
        pending.verticalVane = position;
        updatePending = true;
        logger.log("Setting vertical vane to %d", value);
    }
}

void GreeAc::loop() {
    if (relay.getOnSeconds() <= startupSeconds) {
        if (!relay.isOn()) {
            pending = {};
            updatePending = false;
        }
        if (hasPolled) {
            resetSession();
            hasPolled = false;
        }
        return;
    }

    const uint32_t now = millis();
    if (activeCommand != Command::None) {
        receive(now);
        if (activeCommand != Command::None && now - commandSentAt >= replyTimeoutMs) {
            if (activeCommand == Command::Set) {
                failSet("reply timed out");
            } else {
                failPoll("reply timed out");
            }
        }
        return;
    }

    if (hasPolled && now - pollAt < pollIntervalMs) {
        if (bound && updatePending) {
            sendCommand(Command::Set, now);
        }
        return;
    }
    hasPolled = true;
    pollAt = now;
    if (!bound && udp.begin(0) == 0) {
        failPoll("could not open UDP socket");
        return;
    }
    sendCommand(bound ? Command::PollStatus : Command::Discover, now);
}

void GreeAc::sendCommand(Command command, uint32_t now) {
    bool sent = false;
    char payload[160];
    if (command == Command::Discover) {
        constexpr char scan[] = R"({"t":"scan"})";
        sent = sendPacket(udp, scan, sizeof(scan) - 1);
    } else if (command == Command::Bind) {
        snprintf(payload, sizeof(payload), R"({"t":"bind","mac":"%s","uid":0})", moduleMac);
        sent = sendPacked(udp, moduleMac, payload, 1, bootstrapKey);
    } else if (command == Command::PollStatus) {
        snprintf(payload, sizeof(payload),
            R"({"t":"status","mac":"%s","cols":["Pow","Mod","SetTem","WdSpd","SwingLfRig","SwUpDn"]})",
            moduleMac);
        sent = sendPacked(udp, moduleMac, payload, 0, deviceKey.data());
    } else if (command == Command::Set) {
        sent = sendSettings();
        pending = {};
        updatePending = false;
    }

    if (!sent) {
        if (command == Command::Set) {
            failSet("could not send request");
        } else {
            failPoll("could not send request");
        }
        return;
    }
    activeCommand = command;
    commandSentAt = now;
}

bool GreeAc::sendSettings() {
    Json command(cJSON_CreateObject(), cJSON_Delete);
    if (!cJSON_AddStringToObject(command.get(), "t", "cmd") ||
        !cJSON_AddStringToObject(command.get(), "mac", moduleMac)) {
        return false;
    }
    cJSON* options = cJSON_AddArrayToObject(command.get(), "opt");
    cJSON* values = cJSON_AddArrayToObject(command.get(), "p");
    if (!options || !values) {
        return false;
    }

    const auto add = [options, values](const char* field, auto value) {
        if (!value) {
            return true;
        }
        Json option(cJSON_CreateString(field), cJSON_Delete);
        Json number(cJSON_CreateNumber(static_cast<int>(*value)), cJSON_Delete);
        if (!option || !number) {
            return false;
        }
        cJSON_AddItemToArray(options, option.release());
        cJSON_AddItemToArray(values, number.release());
        return true;
    };
    const auto celsius = pending.setpointC ? std::optional<int>(0) : std::nullopt;
    char payload[160];
    return add("Pow", pending.power) && add("Mod", pending.mode) &&
        add("SetTem", pending.setpointC) && add("TemUn", celsius) && add("TemRec", celsius) &&
        add("WdSpd", pending.fan) && add("SwingLfRig", pending.horizontalVane) &&
        add("SwUpDn", pending.verticalVane) &&
        cJSON_PrintPreallocated(command.get(), payload, sizeof(payload), false) &&
        sendPacked(udp, moduleMac, payload, 0, deviceKey.data());
}

void GreeAc::receive(uint32_t now) {
    const int packetSize = udp.parsePacket();
    if (packetSize <= 0) {
        return;
    }
    if (packetSize > static_cast<int>(maxPacketSize) ||
        udp.remoteIP() != moduleAddress || udp.remotePort() != modulePort) {
        udp.clear();
        return;
    }

    char packet[maxPacketSize + 1];
    if (udp.read(packet, packetSize) != packetSize || memchr(packet, '\0', packetSize)) {
        udp.clear();
        return;
    }
    packet[packetSize] = '\0';
    const Json envelope = parseObject(packet, packetSize);
    const unsigned char* key = bound ? deviceKey.data() : bootstrapKey;
    // Stock modules can send V1 discovery replies even when binding and status use V2.
    const bool discoveryV1 = activeCommand == Command::Discover &&
        !cJSON_GetObjectItemCaseSensitive(envelope.get(), "tag");
    const Json payload = discoveryV1 ? decryptDiscoveryV1(envelope.get()) : decryptReply(envelope.get(), key);
    if (!payload) {
        return;
    }
    const char* type = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(payload.get(), "t"));
    if (!type) {
        return;
    }

    if (activeCommand == Command::Discover) {
        if (strcmp(type, "dev") != 0) {
            return;
        }
        const char* mac = discoveryMac(payload.get());
        if (mac && strlen(mac) == sizeof(moduleMac) - 1 &&
            strspn(mac, "0123456789abcdefABCDEF") == sizeof(moduleMac) - 1) {
            memcpy(moduleMac, mac, sizeof(moduleMac));
            sendCommand(Command::Bind, now);
        }
        return;
    }

    if (activeCommand == Command::Bind && strcmp(type, "bindok") == 0) {
        const char* newKey = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(payload.get(), "key"));
        if (!newKey || strlen(newKey) != deviceKey.size() || !successResult(payload.get())) {
            failPoll("invalid bind reply");
            return;
        }
        memcpy(deviceKey.data(), newKey, deviceKey.size());
        bound = true;
        sendCommand(Command::PollStatus, now);
    } else if (activeCommand == Command::PollStatus && strcmp(type, "dat") == 0) {
        if (!successResult(payload.get()) || !readStatus(payload.get())) {
            failPoll("invalid status reply");
            return;
        }
        activeCommand = Command::None;
    } else if (activeCommand == Command::Set && strcmp(type, "res") == 0) {
        const char* mac = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(payload.get(), "mac"));
        if (!mac) {
            mac = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(envelope.get(), "cid"));
        }
        if (!mac || strcmp(mac, moduleMac) != 0) {
            return;
        }
        if (!successResult(payload.get())) {
            failSet("AC rejected request");
            return;
        }
        activeCommand = Command::None;
    }
}

bool GreeAc::readStatus(const cJSON* payload) {
    const cJSON* columns = cJSON_GetObjectItemCaseSensitive(payload, "cols");
    const cJSON* values = cJSON_GetObjectItemCaseSensitive(payload, "dat");
    if (!cJSON_IsArray(columns) || !cJSON_IsArray(values) ||
        cJSON_GetArraySize(columns) != cJSON_GetArraySize(values)) {
        return false;
    }

    State next;
    const cJSON* value = values->child;
    for (const cJSON* column = columns->child; column; column = column->next, value = value->next) {
        const char* name = cJSON_GetStringValue(column);
        if (!name || !cJSON_IsNumber(value) || value->valuedouble != value->valueint) {
            continue;
        }
        const int number = value->valueint;
        if (strcmp(name, "Pow") == 0) {
            next.power = decodeEnum(number, Power::Off, Power::On);
        } else if (strcmp(name, "Mod") == 0) {
            next.mode = decodeEnum(number, Mode::Auto, Mode::Heat);
        } else if (strcmp(name, "SetTem") == 0 && number >= 0 && number <= UINT8_MAX) {
            next.setpointC = number;
        } else if (strcmp(name, "WdSpd") == 0) {
            next.fan = decodeEnum(number, FanSpeed::Auto, FanSpeed::High);
        } else if (strcmp(name, "SwingLfRig") == 0) {
            next.horizontalVane = decodeEnum(number, HorizontalVane::Default, HorizontalVane::Right);
        } else if (strcmp(name, "SwUpDn") == 0) {
            next.verticalVane = decodeEnum(number, VerticalVane::Default, VerticalVane::BottomSwing);
        }
    }
    current = next;
    return true;
}

void GreeAc::resetSession() {
    udp.stop();
    activeCommand = Command::None;
    bound = false;
    moduleMac[0] = '\0';
    deviceKey.fill(0);
    current = {};
}

void GreeAc::failPoll(const char* reason) {
    logger.log("Gree AC poll: %s", reason);
    resetSession();
}

void GreeAc::failSet(const char* reason) {
    logger.log("Gree AC command: %s", reason);
    activeCommand = Command::None;
}
