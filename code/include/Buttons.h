#pragma once
#include <Arduino.h>
#include "PeltierController.h"

class Buttons {
public:
    void begin();
    void tick(PeltierController &controller);
private:
    struct Button {
        uint8_t pin;
        int idle = HIGH;
        int reading = HIGH;
        int stable = HIGH;
        uint32_t changeAt = 0;
        bool event = false;
    };
    Button plus_{}, minus_{};
    uint32_t bothSince_ = 0;
    bool bothHandled_ = false;
    bool suppressUntilRelease_ = false;
    int lastDirection_ = 0;
    uint32_t lastPressAt_ = 0;
    void stepTarget(PeltierController &controller, int direction);
    static void initialize(Button &b, uint8_t pin);
    static void update(Button &b);
    static bool held(const Button &b) { return b.stable != b.idle; }
};
