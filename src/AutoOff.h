#ifndef _AUTO_OFF_H_
#define _AUTO_OFF_H_

#include <stdint.h>

class AutoOff {
    public:
        void begin();
        void loop();
    private:
        uint32_t lowPowerSince = 0;
        bool lowPowerTimerActive = false;
};

#endif
