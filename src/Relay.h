#ifndef _RELAY_H_
#define _RELAY_H_

#include <stdint.h>

class Relay {
    public:
        void begin();
        void on();
        void off();
        bool isOn() const { return outputOn; }
        long getOnSeconds() const;
    private:
        uint32_t turnedOnAtMs = 0;
        bool outputOn = false;
};

#endif
