#pragma once
#include <Arduino.h>
#include "TemperatureSensors.h"

class PeltierController {
public:
    enum class Mode { AUTO_PI, MANUAL };
    void begin();
    void onTemperatureReading(const TemperatureSensors &sensor);
    void tick(const TemperatureSensors &sensor);
    bool changeTarget(int tenths);
    bool setTarget(float degreesC);
    bool setEnabled(bool enabled);
    void setMode(Mode next);
    void setManualPercent(int value);
    bool enabled() const { return enabled_; }
    bool initialized() const { return targetInitialized_; }
    bool sensorOK() const { return sensorsOK_; }
    bool coldLocked() const { return coldLock_; }
    bool pwmReady() const { return pwmReady_; }
    int pwm() const { return pwmPercent_; }
    int manualPercent() const { return manualPercent_; }
    float target() const { return targetTemp_; }
    Mode mode() const { return mode_; }
    const char* status() const;
private:
    void setPWM(int percentage);
    void calculatePI(float dt);
    void resetPID();
    bool pwmReady_ = false;
    bool sensorsOK_ = false;
    bool targetInitialized_ = false;
    bool coldLock_ = false;
    bool enabled_ = false;  // Arm only after the first valid reading.
    bool firstReadingPending_ = true;
    Mode mode_ = Mode::AUTO_PI;
    float targetTemp_ = 0.0f;
    float airTemp_ = NAN;
    float coldTemp_ = NAN;
    float integral_ = 0.0f;
    float previousAir_ = 0.0f;
    bool havePrevious_ = false;
    uint32_t lastPIDMs_ = 0;
    int pwmPercent_ = 0;
    int manualPercent_ = 25;
};
