#pragma once

#include <WiFiUdp.h>
#include <array>
#include <optional>

class Logger;
class Relay;
struct cJSON;

class GreeAc {
    public:
        // These values match the Gree LAN protocol.
        enum class Power { Off = 0, On = 1 };
        enum class Mode { Auto = 0, Cool = 1, Dry = 2, FanOnly = 3, Heat = 4 };
        enum class FanSpeed { Auto = 0, Low = 1, MediumLow = 2, Medium = 3, MediumHigh = 4, High = 5 };
        enum class HorizontalVane {
            Default = 0, FullSwing = 1, Left = 2, CenterLeft = 3, Center = 4, CenterRight = 5, Right = 6
        };
        enum class VerticalVane {
            Default = 0, FullSwing = 1,
            Top = 2, Upper = 3, Middle = 4, Lower = 5, Bottom = 6,
            TopSwing = 7, UpperSwing = 8, MiddleSwing = 9, LowerSwing = 10, BottomSwing = 11
        };

        GreeAc(const Relay& relay, Logger& logger);
        void loop();

        std::optional<Power> getPower() const { return state.power; }
        std::optional<Mode> getMode() const { return state.mode; }
        std::optional<int> getSetpointC() const { return state.setpointC; }
        std::optional<FanSpeed> getFan() const { return state.fan; }
        std::optional<HorizontalVane> getHorizontalVane() const { return state.horizontalVane; }
        std::optional<VerticalVane> getVerticalVane() const { return state.verticalVane; }

    private:
        enum class Reply { None, Discovery, Bind, Status };

        struct State {
            std::optional<Power> power;
            std::optional<Mode> mode;
            std::optional<int> setpointC;
            std::optional<FanSpeed> fan;
            std::optional<HorizontalVane> horizontalVane;
            std::optional<VerticalVane> verticalVane;
        };

        void request(Reply reply, uint32_t now);
        void receive(uint32_t now);
        bool readStatus(const cJSON* payload);
        void resetSession();
        void failPoll(const char* reason);

        const Relay& relay;
        Logger& logger;
        WiFiUDP udp;
        State state;
        char moduleMac[13]{};
        std::array<unsigned char, 16> deviceKey{};
        bool bound = false;
        bool hasPolled = false;
        uint32_t pollAt = 0;
        uint32_t requestAt = 0;
        Reply pendingReply = Reply::None;
};
