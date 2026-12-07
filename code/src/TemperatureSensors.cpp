#include "TemperatureSensors.h"
#include <math.h>

namespace {
// Fixed ROM addresses from your two DS18B20 sensors.
const DeviceAddress COLD_ROM = {0x28, 0xE0, 0x50, 0xCC, 0x00, 0x00, 0x00, 0x89};
const DeviceAddress AIR_ROM  = {0x28, 0xAC, 0xCF, 0xC8, 0x00, 0x00, 0x00, 0x57};
constexpr uint32_t CONVERSION_MS = 800; // DS18B20, 12 bits: up to 750 ms
}

TemperatureSensors::TemperatureSensors()
    : bus_(Config::ONEWIRE_PIN), dallas_(&bus_) {}

bool TemperatureSensors::isValidTemperature(float v) {
    return isfinite(v) && v >= -55.0f && v <= 125.0f &&
           v != DEVICE_DISCONNECTED_C && v != 85.0f;
}

void TemperatureSensors::begin() {
    dallas_.begin();
    dallas_.setWaitForConversion(false);
    dallas_.setResolution(COLD_ROM, 12);
    dallas_.setResolution(AIR_ROM, 12);
    dallas_.requestTemperatures();
    requestMs_ = millis();
    Serial.printf("DS18B20 detected: %d\n", dallas_.getDeviceCount());
}

bool TemperatureSensors::tick() {
    const uint32_t now = millis();
    if ((uint32_t)(now - requestMs_) < CONVERSION_MS) return false;

    coldC_ = dallas_.getTempC(COLD_ROM);
    airC_ = dallas_.getTempC(AIR_ROM);
    valid_ = isValidTemperature(coldC_) && isValidTemperature(airC_);
    hasReading_ = true;
    lastReadingMs_ = now;

    dallas_.requestTemperatures();
    requestMs_ = now;
    return true;
}
