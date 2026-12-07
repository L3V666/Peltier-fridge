#pragma once
#include <Arduino.h>

namespace Config {
// This project targets a classic ESP32 DevKit (not ESP32-C3/S3).
static constexpr uint8_t SDA_PIN = 21;
static constexpr uint8_t SCL_PIN = 22;
static constexpr uint8_t ONEWIRE_PIN = 18;
static constexpr uint8_t PLUS_PIN = 32;
static constexpr uint8_t MINUS_PIN = 33;
static constexpr uint8_t MOSFET_PIN = 25;

static constexpr uint8_t OLED_ADDR = 0x3C;
static constexpr uint32_t PWM_FREQ_HZ = 1000;
static constexpr uint8_t PWM_RES_BITS = 8;
static constexpr uint8_t PWM_CHANNEL = 0; // ESP32 Arduino 2.x only
static constexpr int MAX_PWM_PERCENT = 100; // NOT a current or thermal safety limit!
static constexpr int MAX_PWM_STEP_UP = 5;    // % per fresh temperature reading

static constexpr uint32_t TARGET_FAST_PRESS_MS = 400; // same direction, successive presses
static constexpr float TARGET_MIN_C = 0.0f;
static constexpr float TARGET_MAX_C = 40.0f;
static constexpr float KP = 8.0f;           // % / degree C
static constexpr float KI = 0.03f;          // % / (degree C * second)
static constexpr float KD = 0.0f;           // % / (degree C / second); PI by default
static constexpr float COLD_CUTOFF_C = -5.0f; // NOT a hot-side protection
static constexpr float COLD_RESET_C = -3.0f;
static constexpr uint32_t SENSOR_TIMEOUT_MS = 3000;

// Open Wi-Fi AP. No Wi-Fi password and no HTTP login.
// Anyone within Wi-Fi range can access the control panel.
static const char AP_SSID[] = "Peltier-Fridge";

// Optionally connect ESP32 to a router; leave empty for AP-only mode.
static const char ROUTER_SSID[] = "";
static const char ROUTER_PASSWORD[] = "";
}
