#include "PowerMonitor.h"
#include <driver/gpio.h>

void LED::begin() {
    pinMode(LED_PIN, OUTPUT);
    digitalWrite(LED_PIN, HIGH);
    gpio_hold_dis(static_cast<gpio_num_t>(LED_PIN));

#ifdef LED2_PIN
    pinMode(LED2_PIN, OUTPUT);
    analogWrite(LED2_PIN, 1023);
#endif
}

void LED::loop() {
    if (wifi.isInAPMode()) {
        digitalWrite(LED_PIN, LOW);
    } else {
        digitalWrite(LED_PIN, HIGH);
    }
}

void LED::blink() {
    digitalWrite(LED_PIN, LOW);
    delay(200);
    digitalWrite(LED_PIN, HIGH);
}

void LED::blink2() {
#ifdef LED2_PIN
    analogWrite(LED2_PIN, 0);
    delay(200);
    analogWrite(LED2_PIN, 1023);
#endif
}
