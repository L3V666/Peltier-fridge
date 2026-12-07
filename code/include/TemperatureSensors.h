#pragma once
#include <Arduino.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include "Config.h"

class TemperatureSensors {
public:
    TemperatureSensors();
    void begin();
    bool tick(); // true when a new reading (valid or invalid) has arrived
    bool valid() const { return valid_; }
    bool hasReading() const { return hasReading_; }
    float cold() const { return coldC_; }
    float air() const { return airC_; }
    uint32_t lastReadingMs() const { return lastReadingMs_; }
private:
    OneWire bus_;
    DallasTemperature dallas_;
    float coldC_ = NAN;
    float airC_ = NAN;
    bool valid_ = false;
    bool hasReading_ = false;
    uint32_t requestMs_ = 0;
    uint32_t lastReadingMs_ = 0;
    static bool isValidTemperature(float value);
};
