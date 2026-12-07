#include "PeltierController.h"
#include "Config.h"
#include <esp_arduino_version.h>
#include <math.h>

namespace {
int toDuty(int percent) {
#if ESP_ARDUINO_VERSION_MAJOR >= 4
    // Arduino-ESP32 4.x: duty 2^resolution is explicitly full-on.
    return percent * 256 / 100;
#else
    return percent * 255 / 100;
#endif
}
}

void PeltierController::begin() {
    pinMode(Config::MOSFET_PIN, OUTPUT);
    digitalWrite(Config::MOSFET_PIN, LOW);
#if ESP_ARDUINO_VERSION_MAJOR >= 3
    pwmReady_ = ledcAttach(Config::MOSFET_PIN,
                           Config::PWM_FREQ_HZ, Config::PWM_RES_BITS);
#else
    const double actualFreq = ledcSetup(Config::PWM_CHANNEL,
                                         Config::PWM_FREQ_HZ, Config::PWM_RES_BITS);
    if (actualFreq > 0) ledcAttachPin(Config::MOSFET_PIN, Config::PWM_CHANNEL);
    pwmReady_ = actualFreq > 0;
#endif
    setPWM(0);
    if (!pwmReady_) Serial.println("ERROR: LEDC PWM initialization failed");
}

void PeltierController::setPWM(int percentage) {
    percentage = constrain(percentage, 0, Config::MAX_PWM_PERCENT);
    if (!pwmReady_) percentage = 0;
    pwmPercent_ = percentage;
    if (!pwmReady_) {
        digitalWrite(Config::MOSFET_PIN, LOW);
        return;
    }
#if ESP_ARDUINO_VERSION_MAJOR >= 3
    ledcWrite(Config::MOSFET_PIN, toDuty(percentage));
#else
    ledcWrite(Config::PWM_CHANNEL, toDuty(percentage));
#endif
}

void PeltierController::resetPID() {
    integral_ = 0.0f;
    havePrevious_ = false;
    lastPIDMs_ = 0;
}

bool PeltierController::setTarget(float degreesC) {
    if (!isfinite(degreesC) || !targetInitialized_ ||
        degreesC < Config::TARGET_MIN_C || degreesC > Config::TARGET_MAX_C)
        return false;
    targetTemp_ = roundf(degreesC * 10.0f) / 10.0f;
    resetPID();
    return true;
}

bool PeltierController::changeTarget(int tenths) {
    if (!targetInitialized_ || (tenths != 1 && tenths != -1 &&
                               tenths != 10 && tenths != -10)) return false;
    const int current = (int)lroundf(targetTemp_ * 10.0f);
    const int low = (int)lroundf(Config::TARGET_MIN_C * 10.0f);
    const int high = (int)lroundf(Config::TARGET_MAX_C * 10.0f);
    const int next = constrain(current + tenths, low, high);
    return setTarget(next / 10.0f);
}

bool PeltierController::setEnabled(bool enable) {
    if (!enable) {
        enabled_ = false;
        resetPID();
        setPWM(0);
        return true;
    }
    if (!pwmReady_ || !sensorsOK_ || !targetInitialized_ || coldLock_) return false;
    enabled_ = true;
    resetPID();
    setPWM(0); // Ramp up on subsequent temperature readings.
    return true;
}

void PeltierController::setMode(Mode next) {
    if (mode_ == next) return;
    mode_ = next;
    resetPID();
    setPWM(0); // switch modes without a power jump
}

void PeltierController::setManualPercent(int value) {
    manualPercent_ = constrain(value, 0, Config::MAX_PWM_PERCENT);
}

void PeltierController::calculatePI(float dt) {
    if (dt <= 0.0f || dt > 5.0f) dt = 0.8f;
    const float error = airTemp_ - targetTemp_;
    float derivative = 0.0f;
    if (havePrevious_) derivative = -(airTemp_ - previousAir_) / dt;
    previousAir_ = airTemp_;
    havePrevious_ = true;

    // If already colder than target, stop; no unneeded cooling.
    if (error <= -0.3f) {
        resetPID();
        setPWM(0);
        return;
    }

    const float candidateI = constrain(
        integral_ + Config::KI * error * dt,
        0.0f, (float)Config::MAX_PWM_PERCENT);
    const float trial = Config::KP * error + candidateI + Config::KD * derivative;
    // Conditional integration: anti-windup at either limit.
    if (!((trial > Config::MAX_PWM_PERCENT && error > 0.0f) ||
          (trial < 0.0f && error < 0.0f))) {
        integral_ = candidateI;
    }

    const float output = constrain(
        Config::KP * error + integral_ + Config::KD * derivative,
        0.0f, (float)Config::MAX_PWM_PERCENT);
    const int requested = (int)lroundf(output);
    // Limit only the upward ramp, never delay a shutdown.
    setPWM(min(requested, pwmPercent_ + Config::MAX_PWM_STEP_UP));
}

void PeltierController::onTemperatureReading(const TemperatureSensors &s) {
    const bool firstReading = firstReadingPending_;
    firstReadingPending_ = false;
    sensorsOK_ = s.valid();
    airTemp_ = s.air();
    coldTemp_ = s.cold();

    if (!sensorsOK_) {
        setEnabled(false); // Never automatically resume after sensor fault.
        return;
    }
    if (!targetInitialized_) {
        targetTemp_ = constrain(airTemp_, Config::TARGET_MIN_C, Config::TARGET_MAX_C);
        targetInitialized_ = true;
        Serial.printf("Initial TARGET = AIR = %.1f C\n", targetTemp_);
    }

    if (coldTemp_ <= Config::COLD_CUTOFF_C) {
        coldLock_ = true;
        setEnabled(false);
    } else if (coldTemp_ >= Config::COLD_RESET_C) {
        coldLock_ = false;
    }

    // Automatic arming only at boot, never after a sensor fault or manual stop.
    // Initial TARGET is AIR, so PI starts with zero cooling demand.
    if (firstReading && !coldLock_) setEnabled(true);

    const uint32_t now = millis();
    const float dt = lastPIDMs_ ? ((uint32_t)(now - lastPIDMs_) / 1000.0f) : 0.8f;
    lastPIDMs_ = now;
    if (!enabled_ || coldLock_) { setPWM(0); return; }
    if (mode_ == Mode::AUTO_PI) {
        calculatePI(dt);
    } else {
        setPWM(min(manualPercent_, pwmPercent_ + Config::MAX_PWM_STEP_UP));
    }
}

void PeltierController::tick(const TemperatureSensors &sensor) {
    if (enabled_ &&
        (!sensor.hasReading() ||
         (uint32_t)(millis() - sensor.lastReadingMs()) > Config::SENSOR_TIMEOUT_MS)) {
        sensorsOK_ = false;
        setEnabled(false);
    }
}

const char* PeltierController::status() const {
    if (!pwmReady_) return "PWM_ERROR";
    if (!sensorsOK_) return "SENSOR_ERROR";
    if (coldLock_) return "COLD_LIMIT";
    if (!enabled_) return "OFF";
    if (pwmPercent_ == 0) return "READY";
    return "COOLING";
}
