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

void GreeAc::loop() {
    if (relay.getOnSeconds() <= startupSeconds) {
        if (hasPolled) {
            resetSession();
            hasPolled = false;
        }
        return;
    }

    const uint32_t now = millis();
    if (pendingReply != Reply::None) {
        receive(now);
        if (pendingReply != Reply::None && now - requestAt >= replyTimeoutMs) {
            failPoll("reply timed out");
        }
        return;
    }

    if (hasPolled && now - pollAt < pollIntervalMs) {
        return;
    }
    hasPolled = true;
    pollAt = now;
    if (!bound && udp.begin(0) == 0) {
        failPoll("could not open UDP socket");
        return;
    }
    request(bound ? Reply::Status : Reply::Discovery, now);
}

void GreeAc::request(Reply reply, uint32_t now) {
    bool sent = false;
    char payload[160];
    if (reply == Reply::Discovery) {
        constexpr char scan[] = R"({"t":"scan"})";
        sent = sendPacket(udp, scan, sizeof(scan) - 1);
    } else if (reply == Reply::Bind) {
        snprintf(payload, sizeof(payload), R"({"t":"bind","mac":"%s","uid":0})", moduleMac);
        sent = sendPacked(udp, moduleMac, payload, 1, bootstrapKey);
    } else if (reply == Reply::Status) {
        snprintf(payload, sizeof(payload),
            R"({"t":"status","mac":"%s","cols":["Pow","Mod","SetTem","WdSpd","SwingLfRig","SwUpDn"]})",
            moduleMac);
        sent = sendPacked(udp, moduleMac, payload, 0, deviceKey.data());
    }

    if (!sent) {
        failPoll("could not send request");
        return;
    }
    pendingReply = reply;
    requestAt = now;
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
    const unsigned char* key = pendingReply == Reply::Status ? deviceKey.data() : bootstrapKey;
    // Stock modules can send V1 discovery replies even when binding and status use V2.
    const bool discoveryV1 = pendingReply == Reply::Discovery &&
        !cJSON_GetObjectItemCaseSensitive(envelope.get(), "tag");
    const Json payload = discoveryV1 ? decryptDiscoveryV1(envelope.get()) : decryptReply(envelope.get(), key);
    if (!payload) {
        return;
    }
    const char* type = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(payload.get(), "t"));
    if (!type) {
        return;
    }

    if (pendingReply == Reply::Discovery) {
        if (strcmp(type, "dev") != 0) {
            return;
        }
        const char* mac = discoveryMac(payload.get());
        if (mac && strlen(mac) == sizeof(moduleMac) - 1 &&
            strspn(mac, "0123456789abcdefABCDEF") == sizeof(moduleMac) - 1) {
            memcpy(moduleMac, mac, sizeof(moduleMac));
            request(Reply::Bind, now);
        }
        return;
    }

    if (pendingReply == Reply::Bind && strcmp(type, "bindok") == 0) {
        const char* newKey = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(payload.get(), "key"));
        if (!newKey || strlen(newKey) != deviceKey.size() || !successResult(payload.get())) {
            failPoll("invalid bind reply");
            return;
        }
        memcpy(deviceKey.data(), newKey, deviceKey.size());
        bound = true;
        request(Reply::Status, now);
    } else if (pendingReply == Reply::Status && strcmp(type, "dat") == 0) {
        if (!successResult(payload.get()) || !readStatus(payload.get())) {
            failPoll("invalid status reply");
            return;
        }
        pendingReply = Reply::None;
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
    state = next;
    return true;
}

void GreeAc::resetSession() {
    udp.stop();
    pendingReply = Reply::None;
    bound = false;
    moduleMac[0] = '\0';
    deviceKey.fill(0);
    state = {};
}

void GreeAc::failPoll(const char* reason) {
    logger.log("Gree AC poll: %s", reason);
    resetSession();
}
