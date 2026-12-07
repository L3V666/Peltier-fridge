#include <Arduino.h>
#include "Config.h"
#include "TemperatureSensors.h"
#include "PeltierController.h"
#include "Buttons.h"
#include "DisplayUI.h"
#include "WebPortal.h"

TemperatureSensors sensors;
PeltierController peltier;
Buttons buttons;
DisplayUI displayUI;
WebPortal web(sensors, peltier);

void setup() {
    Serial.begin(115200);
    // Output must be initialized OFF before Wi-Fi, display and sensors.
    peltier.begin();
    buttons.begin();
    sensors.begin();
    displayUI.begin();
    web.begin();
    Serial.println("Boot: PWM OFF until first valid reading; PI auto-arms once. Hold both buttons 2 sec for local stop/rearm.");
}

void loop() {
    if (sensors.tick()) {
        peltier.onTemperatureReading(sensors);
        Serial.printf("AIR=%.2f COLD=%.2f TARGET=%.1f PWM=%d%% STATE=%s\n",
                      sensors.air(), sensors.cold(), peltier.target(),
                      peltier.pwm(), peltier.status());
    }
    peltier.tick(sensors);
    buttons.tick(peltier);
    displayUI.tick(sensors, peltier);
    web.tick();
    delay(1);
}
