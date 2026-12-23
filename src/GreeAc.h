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
        void setPower(Power power);
        void setMode(Mode mode);
        void setSetpointC(int setpoint);
        void setFan(FanSpeed speed);
        void setHorizontalVane(HorizontalVane position);
        void setVerticalVane(VerticalVane position);
        static const char* powerToString(Power power);
        static const char* modeToString(Mode mode);
        static const char* fanToString(FanSpeed speed);
        static const char* horizontalVaneToString(HorizontalVane position);
        static const char* verticalVaneToString(VerticalVane position);
        static constexpr int minSetpointC = 8;
        static constexpr int maxSetpointC = 30;

        std::optional<Power> getPower() const { return current.power; }
        std::optional<Mode> getMode() const { return current.mode; }
        std::optional<int> getSetpointC() const { return current.setpointC; }
        std::optional<FanSpeed> getFan() const { return current.fan; }
        std::optional<HorizontalVane> getHorizontalVane() const { return current.horizontalVane; }
        std::optional<VerticalVane> getVerticalVane() const { return current.verticalVane; }

    private:
        enum class Command { None, Discover, Bind, PollStatus, Set };

        struct State {
            std::optional<Power> power;
            std::optional<Mode> mode;
            std::optional<int> setpointC;
            std::optional<FanSpeed> fan;
            std::optional<HorizontalVane> horizontalVane;
            std::optional<VerticalVane> verticalVane;
        };

        void sendCommand(Command command, uint32_t now);
        bool sendSettings();
        void receive(uint32_t now);
        bool readStatus(const cJSON* payload);
        void resetSession();
        void failPoll(const char* reason);
        void failSet(const char* reason);

        const Relay& relay;
        Logger& logger;
        WiFiUDP udp;
        State current;
        State pending;
        bool updatePending = false;
        char moduleMac[13]{};
        std::array<unsigned char, 16> deviceKey{};
        bool bound = false;
        bool hasPolled = false;
        uint32_t pollAt = 0;
        uint32_t commandSentAt = 0;
        Command activeCommand = Command::None;
};
