#include <Arduino.h>
#include <Wire.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <esp_arduino_version.h>
#include <math.h>

// ====================================================
//  PELTIER FRIDGE — PID (initially PI: Kd = 0)
//  ESP32 + SSD1306 + 2 x DS18B20 + ZX-517
// ====================================================

// Pins
constexpr uint8_t PIN_SDA = 21;
constexpr uint8_t PIN_SCL = 22;
constexpr uint8_t PIN_ONEWIRE = 18;
constexpr uint8_t PIN_BTN_PLUS = 32;
constexpr uint8_t PIN_BTN_MINUS = 33;
constexpr uint8_t PIN_MOSFET = 25;

// Display
constexpr uint8_t OLED_ADDR = 0x3C;
constexpr int OLED_WIDTH = 128;
constexpr int OLED_HEIGHT = 64;

// PWM
constexpr uint32_t PWM_FREQUENCY = 1000;
constexpr uint8_t PWM_RESOLUTION = 8;
constexpr uint8_t PWM_CHANNEL = 0;  // Arduino-ESP32 2.x only
constexpr int PWM_MAX_PERCENT = 100; // Initial test limit, NOT a current limit
constexpr int PWM_MAX_RISE_PER_STEP = 5;

// Temperature control
constexpr int TARGET_MIN = 0;
constexpr int TARGET_MAX = 30;
float targetTemp = 0.0f;
bool targetInitialized = false; // Set once from the first valid AIR reading
constexpr uint32_t CONTROL_INTERVAL_MS = 1000;

// Initial PID coefficients: % PWM per degree C, per C*second,
// and per (C/second). Tune experimentally.
constexpr float KP = 8.0f;
constexpr float KI = 0.03f;
constexpr float KD = 0.0f;  // Start with PI, enable D only if needed

// Cold-side cutoff, NOT hot-side overheat protection
constexpr float COLD_CUTOFF_C = -5.0f;
constexpr float COLD_RESET_C = -3.0f;

Adafruit_SSD1306 display(OLED_WIDTH, OLED_HEIGHT, &Wire, -1);
OneWire oneWire(PIN_ONEWIRE);
DallasTemperature sensors(&oneWire);

const DeviceAddress COLD_ADDRESS = {
    0x28, 0xE0, 0x50, 0xCC, 0x00, 0x00, 0x00, 0x89
};
const DeviceAddress AIR_ADDRESS = {
    0x28, 0xAC, 0xCF, 0xC8, 0x00, 0x00, 0x00, 0x57
};

float coldTemp = DEVICE_DISCONNECTED_C;
float airTemp = DEVICE_DISCONNECTED_C;
float integralTerm = 0.0f;
float previousAirTemp = 0.0f;
bool havePreviousTemperature = false;
bool coldLock = false;
bool sensorsOK = false;
int pwmPercent = 0;
unsigned long lastControlMs = 0;
unsigned long lastDisplayMs = 0;

struct Button {
    uint8_t pin;
    int idleLevel;
    int lastReading;
    int stableReading;
    unsigned long lastChangeMs;
};
Button buttonPlus  = {PIN_BTN_PLUS, HIGH, HIGH, HIGH, 0};
Button buttonMinus = {PIN_BTN_MINUS, HIGH, HIGH, HIGH, 0};

void initButton(Button &b) {
    pinMode(b.pin, INPUT); // Three-pin button modules have their own circuitry
    delay(20);
    b.idleLevel = digitalRead(b.pin);
    b.lastReading = b.idleLevel;
    b.stableReading = b.idleLevel;
    b.lastChangeMs = millis();
}

bool pressed(Button &b) {
    int reading = digitalRead(b.pin);
    if (reading != b.lastReading) b.lastChangeMs = millis();
    b.lastReading = reading;
    if (millis() - b.lastChangeMs >= 35 && reading != b.stableReading) {
        b.stableReading = reading;
        return reading != b.idleLevel;
    }
    return false;
}

bool validTemp(float t) {
    return isfinite(t) &&
           t != DEVICE_DISCONNECTED_C &&
           t != 85.0f && // Common power-up / incomplete conversion value
           t >= -55.0f && t <= 125.0f;
}

void writePWM(int percent) {
    pwmPercent = constrain(percent, 0, PWM_MAX_PERCENT);
    uint32_t duty = (uint32_t)pwmPercent * 255U / 100U;
#if ESP_ARDUINO_VERSION_MAJOR >= 3
    ledcWrite(PIN_MOSFET, duty);
#else
    ledcWrite(PWM_CHANNEL, duty);
#endif
}

void stopCooling() {
    integralTerm = 0.0f;
    havePreviousTemperature = false;
    writePWM(0);
}

// PID output: 0..PWM_MAX_PERCENT.
// Derivative uses measured air temperature to avoid target-change kick.
// Conditional integration prevents integral windup at output limits.
void updatePID(float dtSeconds) {
    if (!sensorsOK || coldLock || dtSeconds <= 0.0f) {
        stopCooling();
        return;
    }

    float error = airTemp - targetTemp; // Positive means cooling is needed

    float dAirDt = 0.0f;
    if (havePreviousTemperature) {
        dAirDt = (airTemp - previousAirTemp) / dtSeconds;
    }
    previousAirTemp = airTemp;
    havePreviousTemperature = true;

    float proposedIntegral = constrain(
        integralTerm + KI * error * dtSeconds,
        0.0f, (float)PWM_MAX_PERCENT
    );

    float trial = KP * error + proposedIntegral - KD * dAirDt;
    bool windupHigh = trial > PWM_MAX_PERCENT && error > 0.0f;
    bool windupLow = trial < 0.0f && error < 0.0f && integralTerm <= 0.0f;
    if (!windupHigh && !windupLow) {
        integralTerm = proposedIntegral;
    }

    float output = constrain(
        KP * error + integralTerm - KD * dAirDt,
        0.0f, (float)PWM_MAX_PERCENT
    );

    int requested = (int)lroundf(output);
    // Limit increases; allow immediate reductions (safer).
    requested = min(requested, pwmPercent + PWM_MAX_RISE_PER_STEP);
    writePWM(requested);
}

void readSensorsAndControl(float dtSeconds) {
    coldTemp = sensors.getTempC(COLD_ADDRESS);
    airTemp = sensors.getTempC(AIR_ADDRESS);
    sensorsOK = validTemp(coldTemp) && validTemp(airTemp);

    // Start next conversion: 12-bit conversion takes up to 750 ms.
    sensors.requestTemperatures();

    if (!sensorsOK) {
        stopCooling();
        Serial.println("SENSOR ERROR — PELTIER OFF");
        return;
    }

    // Match TARGET to AIR only after the first valid measurements.
    // Later AIR changes must not overwrite a manually selected TARGET.
    if (!targetInitialized) {
        targetTemp = airTemp;
        targetInitialized = true;
        integralTerm = 0.0f;
        havePreviousTemperature = false;
        Serial.printf("INITIAL TARGET = %.1f C (from AIR)\n", targetTemp);
    }

    if (coldTemp <= COLD_CUTOFF_C) coldLock = true;
    if (coldTemp >= COLD_RESET_C) coldLock = false;

    updatePID(dtSeconds);

    Serial.printf("COLD=%.2f AIR=%.2f TARGET=%.1f PWM=%d%% I=%.2f %s\n",
                  coldTemp, airTemp, targetTemp, pwmPercent,
                  integralTerm, coldLock ? "COLD LOCK" : "");
}

void showTemp(float t) {
    if (validTemp(t)) {
        display.print(t, 1);
        display.print(" C");
    } else {
        display.print("ERROR");
    }
}

void updateDisplay() {
    display.clearDisplay();
    display.setTextSize(1);
    display.setTextColor(SSD1306_WHITE);

    display.setCursor(0, 0);
    display.print("COLD:   ");
    showTemp(coldTemp);

    display.setCursor(0, 13);
    display.print("AIR:    ");
    showTemp(airTemp);

    display.setCursor(0, 26);
    display.print("TARGET: ");
    if (targetInitialized) display.print(targetTemp, 1);
    else display.print("--.-");
    display.print(" C");

    display.drawFastHLine(0, 39, 128, SSD1306_WHITE);

    display.setCursor(0, 46);
    display.print("PWM: ");
    display.print(pwmPercent);
    display.print("%");

    display.setCursor(0, 57);
    if (!sensorsOK)       display.print("SENSOR ERROR / OFF");
    else if (coldLock)    display.print("COLD LIMIT / OFF");
    else if (pwmPercent)  display.print("PID COOLING");
    else                  display.print("PID STANDBY");

    display.display();
}

void setup() {
    Serial.begin(115200);
    pinMode(PIN_MOSFET, OUTPUT);
    digitalWrite(PIN_MOSFET, LOW); // Fail-safe initial state

#if ESP_ARDUINO_VERSION_MAJOR >= 3
    if (!ledcAttach(PIN_MOSFET, PWM_FREQUENCY, PWM_RESOLUTION)) {
        Serial.println("LEDC ERROR");
        while (true) delay(1000);
    }
#else
    ledcSetup(PWM_CHANNEL, PWM_FREQUENCY, PWM_RESOLUTION);
    ledcAttachPin(PIN_MOSFET, PWM_CHANNEL);
#endif
    writePWM(0);

    initButton(buttonPlus);
    initButton(buttonMinus);

    Wire.begin(PIN_SDA, PIN_SCL);
    Wire.setClock(100000);

    if (!display.begin(SSD1306_SWITCHCAPVCC, OLED_ADDR)) {
        Serial.println("OLED ERROR — PELTIER OFF");
        writePWM(0);
        while (true) delay(1000);
    }

    sensors.begin();
    sensors.setResolution(COLD_ADDRESS, 12);
    sensors.setResolution(AIR_ADDRESS, 12);
    sensors.setWaitForConversion(false);
    sensors.requestTemperatures();

    Serial.printf("Sensors detected: %d\n", sensors.getDeviceCount());
    lastControlMs = millis();
    lastDisplayMs = millis();
    updateDisplay();
}

void loop() {
    bool targetChanged = false;
    if (pressed(buttonPlus) && targetInitialized && targetTemp < TARGET_MAX) {
        targetTemp = min(targetTemp + 1.0f, (float)TARGET_MAX);
        targetChanged = true;
    }
    if (pressed(buttonMinus) && targetInitialized && targetTemp > TARGET_MIN) {
        targetTemp = max(targetTemp - 1.0f, (float)TARGET_MIN);
        targetChanged = true;
    }
    if (targetChanged) {
        // Avoid carrying old accumulated error into a new setpoint.
        integralTerm = 0.0f;
        havePreviousTemperature = false;
        Serial.printf("NEW TARGET: %.1f C\n", targetTemp);
    }

    unsigned long now = millis();
    if (now - lastControlMs >= CONTROL_INTERVAL_MS) {
        float dt = (now - lastControlMs) / 1000.0f;
        lastControlMs = now;
        readSensorsAndControl(dt);
    }

    if (now - lastDisplayMs >= 300) {
        lastDisplayMs = now;
        updateDisplay();
    }
}
