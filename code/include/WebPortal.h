#pragma once
#include <Arduino.h>
#include <WebServer.h>
#include "TemperatureSensors.h"
#include "PeltierController.h"

class WebPortal {
public:
    WebPortal(TemperatureSensors &s, PeltierController &c);
    void begin();
    void tick();
private:
    TemperatureSensors &sensors_;
    PeltierController &control_;
    WebServer server_;
    bool filesReady_ = false;
    void serveFile(const char *path, const char *mime);
    void apiState();
    void apiTarget();
    void apiTargetStep();
    void apiMode();
    void apiPWM();
    void respondResult(bool ok, const char *message = "Invalid request");
    bool parseFloat(const char *field, float &out);
};
