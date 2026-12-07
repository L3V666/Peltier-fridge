#pragma once
#include <Arduino.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include "TemperatureSensors.h"
#include "PeltierController.h"

class DisplayUI {
public:
    DisplayUI();
    void begin();
    void tick(const TemperatureSensors &s, const PeltierController &c);
private:
    Adafruit_SSD1306 display_;
    bool ready_ = false;
    uint32_t lastDrawMs_ = 0;
    void value(float t);
};
