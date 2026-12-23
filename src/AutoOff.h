#ifndef _AUTO_OFF_H_
#define _AUTO_OFF_H_

#include <stdint.h>

class AutoOff {
    public:
        void loop();

    private:
        uint32_t timerStartedAt = 0;
};

#endif
