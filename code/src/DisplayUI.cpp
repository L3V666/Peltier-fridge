#include "DisplayUI.h"
#include "Config.h"
#include <Wire.h>
#include <math.h>

DisplayUI::DisplayUI() : display_(128, 64, &Wire, -1) {}

void DisplayUI::begin() {
    Wire.begin(Config::SDA_PIN, Config::SCL_PIN);
    Wire.setClock(100000);
    ready_ = display_.begin(SSD1306_SWITCHCAPVCC, Config::OLED_ADDR);
    if (!ready_) Serial.println("OLED not found; web control remains available");
}

void DisplayUI::value(float t) {
    if (isfinite(t) && t >= -55.0f && t <= 125.0f && t != 85.0f) {
        display_.print(t, 1);
        display_.cp437(true);
        display_.write((uint8_t)248); // degree symbol in the built-in CP437 font
        display_.print('C');
    } else display_.print("ERROR");
}

void DisplayUI::tick(const TemperatureSensors &s, const PeltierController &c) {
    if (!ready_ || (uint32_t)(millis() - lastDrawMs_) < 400) return;
    lastDrawMs_ = millis();
    display_.clearDisplay();
    display_.setTextColor(SSD1306_WHITE);
    display_.setTextSize(1);
    display_.setCursor(0, 0);
    display_.print("AIR");
    display_.setTextSize(2);
    display_.setCursor(0, 11);
    if (s.valid()) value(s.air()); else display_.print("--");
    display_.drawFastHLine(0, 31, 128, SSD1306_WHITE);
    display_.setTextSize(1);
    display_.setCursor(0, 34);
    display_.print("TARGET");
    display_.setTextSize(2);
    display_.setCursor(0, 45);
    if (c.initialized()) value(c.target()); else display_.print("--");
    display_.display();
}
