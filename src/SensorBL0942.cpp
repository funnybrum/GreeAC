#include "PowerMonitor.h"

#ifdef SHELLY_1PM_GEN4

#include <driver/gpio.h>

constexpr uint8_t READ_COMMAND = 0x58;
constexpr uint8_t WRITE_COMMAND = 0xa8;
constexpr uint8_t PACKET_HEADER = 0x55;
constexpr uint8_t READ_PACKET[] = {READ_COMMAND, 0xaa};
constexpr size_t PACKET_SIZE = 23;
constexpr uint32_t POLL_INTERVAL_MS = 1000;
constexpr uint32_t READING_TIMEOUT_MS = 2000;

// Shelly 1PM Gen4 voltage divider and assumed current shunt.
constexpr float VOLTAGE_DIVIDER_HIGH_OHMS = 1400000.0f;
constexpr float VOLTAGE_DIVIDER_LOW_OHMS = 330.0f;
constexpr float CURRENT_SHUNT_OHMS = 0.001f;
constexpr float VOLTAGE_INPUT_MV_PER_VOLT =
    1000.0f * VOLTAGE_DIVIDER_LOW_OHMS / (VOLTAGE_DIVIDER_HIGH_OHMS + VOLTAGE_DIVIDER_LOW_OHMS);
constexpr float CURRENT_INPUT_MV_PER_AMP = 1000.0f * CURRENT_SHUNT_OHMS;

// BL0942 datasheet v1.10, sections 2.2, 2.4 and 2.5. Inputs are in mV.
constexpr float BL0942_VREF = 1.218f;
constexpr float VOLTAGE_COUNTS_PER_VOLT = 73989.0f * VOLTAGE_INPUT_MV_PER_VOLT / BL0942_VREF;
constexpr float CURRENT_COUNTS_PER_AMP = 305978.0f * CURRENT_INPUT_MV_PER_AMP / BL0942_VREF;
constexpr float POWER_COUNTS_PER_WATT =
    3537.0f * VOLTAGE_INPUT_MV_PER_VOLT * CURRENT_INPUT_MV_PER_AMP / (BL0942_VREF * BL0942_VREF);
constexpr float ENERGY_PER_PULSE_KWH = (1638.4f * 256) / (POWER_COUNTS_PER_WATT * 3600000);

static uint32_t read24(const uint8_t* bytes) {
    return bytes[0] | (uint32_t(bytes[1]) << 8) | (uint32_t(bytes[2]) << 16);
}

static void writeRegister(uint8_t reg, uint8_t value) {
    const uint8_t checksum = uint8_t(~(WRITE_COMMAND + reg + value));
    const uint8_t packet[] = {WRITE_COMMAND, reg, value, 0, 0, checksum};
    Serial1.write(packet, sizeof(packet));
    Serial1.flush();
    delay(1);
}

void PowerSensor::begin() {
    Serial1.begin(9600, SERIAL_8N1, METER_RX_PIN, METER_TX_PIN);
    gpio_pullup_en(static_cast<gpio_num_t>(METER_RX_PIN));

    constexpr uint8_t WRITE_PROTECT_REGISTER = 0x1d;
    constexpr uint8_t MODE_REGISTER = 0x19;
    constexpr uint8_t MODE_50_HZ = 0x87; // Energy counter enabled, absolute accumulation.
    writeRegister(WRITE_PROTECT_REGISTER, 0x55);
    writeRegister(MODE_REGISTER, MODE_50_HZ);
    writeRegister(WRITE_PROTECT_REGISTER, 0x00);
    lastRequest = millis() - POLL_INTERVAL_MS;
}

void PowerSensor::loop() {
    const uint32_t now = millis();
    if (readMeasurements()) {
        lastReading = now;
    }

    if (now - lastReading >= READING_TIMEOUT_MS) {
        voltage = 0;
        current = 0;
        power = 0;
    }

    if (now - lastRequest >= POLL_INTERVAL_MS) {
        // Discard any partial reply before starting the next request.
        while (Serial1.available()) {
            Serial1.read();
        }
        Serial1.write(READ_PACKET, sizeof(READ_PACKET));
        lastRequest = now;
    }
}

bool PowerSensor::readMeasurements() {
    uint8_t packet[PACKET_SIZE];
    while (Serial1.available() >= PACKET_SIZE) {
        if (Serial1.peek() != PACKET_HEADER) {
            Serial1.read();
            continue;
        }
        if (Serial1.read(packet, sizeof(packet)) != sizeof(packet)) {
            return false;
        }

        uint8_t checksum = READ_COMMAND;
        for (size_t i = 0; i < sizeof(packet) - 1; ++i) {
            checksum += packet[i];
        }
        if (uint8_t(~checksum) != packet[sizeof(packet) - 1]) {
            continue;
        }

        // The full reply carries little-endian 24-bit measurements and a 16-bit period.
        const int32_t rawPower = read24(packet + 10);
        const int32_t signedPower = rawPower & 0x800000 ? rawPower - 0x1000000 : rawPower;
        // Report load consumption independently of the meter's shunt orientation.
        power = abs(signedPower) * 1000.0f / POWER_COUNTS_PER_WATT;
        voltage = read24(packet + 4) * 1000.0f / VOLTAGE_COUNTS_PER_VOLT;
        current = read24(packet + 1) * 1000.0f / CURRENT_COUNTS_PER_AMP;
        energyWh = read24(packet + 13) * 1000.0 * ENERGY_PER_PULSE_KWH;
        return true;
    }
    return false;
}

float PowerSensor::getEnergy_Wh() const {
    return energyWh * settings.getSettings()->sensor.powerCoef;
}

float PowerSensor::getVoltage_V() {
    return (float)voltage * settings.getSettings()->sensor.voltageCoef / 1000.0;
}

float PowerSensor::getPower_W() {
    return (float)power * settings.getSettings()->sensor.powerCoef / 1000.0;
}


#endif
