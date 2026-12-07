#include "Buttons.h"
#include "Config.h"

void Buttons::initialize(Button &b, uint8_t pin) {
    b.pin = pin;
    // G/V/S modules have their own output circuitry.
    // INPUT_PULLUP also allows simple active-low 2-wire buttons.
    pinMode(pin, INPUT_PULLUP);
    delay(25);
    b.idle = digitalRead(pin);
    b.reading = b.idle;
    b.stable = b.idle;
    b.changeAt = millis();
}

void Buttons::begin() {
    initialize(plus_, Config::PLUS_PIN);
    initialize(minus_, Config::MINUS_PIN);
}

void Buttons::update(Button &b) {
    b.event = false;
    const int read = digitalRead(b.pin);
    if (read != b.reading) b.changeAt = millis();
    b.reading = read;
    if ((uint32_t)(millis() - b.changeAt) >= 35 && read != b.stable) {
        b.stable = read;
        b.event = (read != b.idle);
    }
}

void Buttons::stepTarget(PeltierController &controller, int direction) {
    if (!controller.initialized()) return;
    const uint32_t now = millis();
    const bool fast = lastDirection_ == direction &&
        (uint32_t)(now - lastPressAt_) <= Config::TARGET_FAST_PRESS_MS;
    if (controller.changeTarget(direction * (fast ? 10 : 1))) {
        lastDirection_ = direction;
        lastPressAt_ = now;
    }
}

void Buttons::tick(PeltierController &controller) {
    update(plus_);
    update(minus_);
    const bool both = held(plus_) && held(minus_);
    if (both) {
        lastDirection_ = 0;
        suppressUntilRelease_ = true;
        if (!bothSince_) bothSince_ = millis();
        if (!bothHandled_ && (uint32_t)(millis() - bothSince_) >= 2000) {
            controller.setEnabled(!controller.enabled());
            bothHandled_ = true;
        }
        return;
    }
    bothSince_ = 0;
    bothHandled_ = false;
    if (suppressUntilRelease_) {
        if (!held(plus_) && !held(minus_)) suppressUntilRelease_ = false;
        return;
    }
    if (plus_.event && !held(minus_)) stepTarget(controller, +1);
    if (minus_.event && !held(plus_)) stepTarget(controller, -1);
}
