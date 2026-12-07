#include "WebPortal.h"
#include "Config.h"
#include <WiFi.h>
#include <LittleFS.h>
#include <math.h>
#include <stdlib.h>

WebPortal::WebPortal(TemperatureSensors &s, PeltierController &c)
    : sensors_(s), control_(c), server_(80) {}

void WebPortal::serveFile(const char *path, const char *mime) {
    if (!filesReady_) {
        server_.send(503, "text/plain; charset=utf-8",
                     "LittleFS is unavailable. Upload File System Image from PlatformIO.");
        return;
    }
    File file = LittleFS.open(path, "r");
    if (!file || file.isDirectory()) {
        server_.send(404, "text/plain", "Web file missing: uploadfs");
        return;
    }
    server_.sendHeader("Cache-Control", "no-store");
    server_.streamFile(file, mime);
    file.close();
}

void WebPortal::respondResult(bool ok, const char *message) {
    if (ok) server_.send(200, "application/json", "{\"ok\":true}");
    else server_.send(409, "application/json", String("{\"ok\":false,\"error\":\"") + message + "\"}");
}

bool WebPortal::parseFloat(const char *field, float &out) {
    if (!server_.hasArg(field)) return false;
    const String raw = server_.arg(field);
    if (raw.isEmpty() || raw.length() > 16) return false;
    char *end = nullptr;
    out = strtof(raw.c_str(), &end);
    return end != raw.c_str() && *end == '\0' && isfinite(out);
}

void WebPortal::apiState() {
    String response;
    response.reserve(380);
    response += "{\"air\":";
    response += sensors_.valid() ? String(sensors_.air(), 2) : "null";
    response += ",\"cold\":";
    response += sensors_.valid() ? String(sensors_.cold(), 2) : "null";
    response += ",\"target\":";
    response += control_.initialized() ? String(control_.target(), 1) : "null";
    response += ",\"pwm\":"; response += control_.pwm();
    response += ",\"manual\":"; response += control_.manualPercent();
    response += ",\"maxPwm\":"; response += Config::MAX_PWM_PERCENT;
    response += ",\"enabled\":"; response += (control_.enabled() ? "true" : "false");
    response += ",\"valid\":"; response += (control_.sensorOK() ? "true" : "false");
    response += ",\"mode\":\"";
    response += control_.mode() == PeltierController::Mode::AUTO_PI ? "pi" : "manual";
    response += "\",\"status\":\"";
    response += control_.status();
    response += "\",\"uptime\":";
    response += String(millis() / 1000UL);
    response += "}";
    server_.sendHeader("Cache-Control", "no-store");
    server_.send(200, "application/json", response);
}

void WebPortal::apiTarget() {
    float value;
    respondResult(parseFloat("value", value) && control_.setTarget(value),
                  "TARGET must be between 0 and 40 C, after first sensor reading");
}
void WebPortal::apiTargetStep() {
    float value;
    if (!parseFloat("value", value) ||
        (value != 1 && value != -1 && value != 10 && value != -10)) {
        respondResult(false, "Step must be +1, -1, +10 or -10 tenths");
        return;
    }
    respondResult(control_.changeTarget((int)value), "TARGET not initialized");
}
void WebPortal::apiMode() {
    const String mode = server_.arg("value");
    if (mode == "pi") control_.setMode(PeltierController::Mode::AUTO_PI);
    else if (mode == "manual") control_.setMode(PeltierController::Mode::MANUAL);
    else { respondResult(false); return; }
    respondResult(true);
}
void WebPortal::apiPWM() {
    float value;
    if (!parseFloat("value", value) || value < 0 || value > Config::MAX_PWM_PERCENT) {
        respondResult(false, "PWM must be between 0 and MAX_PWM_PERCENT");
        return;
    }
    control_.setManualPercent((int)lroundf(value));
    respondResult(true);
}

void WebPortal::begin() {
    filesReady_ = LittleFS.begin(false); // Never silently format stored content.
    if (!filesReady_) Serial.println("LittleFS missing: run PlatformIO uploadfs");

    const bool hasRouter = strlen(Config::ROUTER_SSID) > 0;
    WiFi.mode(hasRouter ? WIFI_AP_STA : WIFI_AP);
    const bool apStarted = WiFi.softAP(Config::AP_SSID);
    Serial.printf("AP: %s (%s)\n", Config::AP_SSID,
                  apStarted ? WiFi.softAPIP().toString().c_str() : "FAILED");
    if (hasRouter) {
        WiFi.begin(Config::ROUTER_SSID, Config::ROUTER_PASSWORD);
        Serial.println("Connecting to router in background...");
    }

    server_.on("/", HTTP_GET, [this]() { serveFile("/index.html", "text/html; charset=utf-8"); });
    server_.on("/admin", HTTP_GET, [this]() { serveFile("/admin.html", "text/html; charset=utf-8"); });
    server_.on("/admin.html", HTTP_GET, [this]() { serveFile("/admin.html", "text/html; charset=utf-8"); });
    server_.on("/home.js", HTTP_GET, [this]() { serveFile("/home.js", "application/javascript; charset=utf-8"); });
    server_.on("/style.css", HTTP_GET, [this]() { serveFile("/style.css", "text/css; charset=utf-8"); });
    server_.on("/app.js", HTTP_GET, [this]() { serveFile("/app.js", "application/javascript; charset=utf-8"); });
    server_.on("/api/state", HTTP_GET, [this]() { apiState(); });
    server_.on("/target-step.js", HTTP_GET, [this]() { serveFile("/target-step.js", "application/javascript; charset=utf-8"); });
    server_.on("/api/target", HTTP_POST, [this]() { apiTarget(); });
    server_.on("/api/target-step", HTTP_POST, [this]() { apiTargetStep(); });
    server_.on("/api/mode", HTTP_POST, [this]() { apiMode(); });
    server_.on("/api/pwm", HTTP_POST, [this]() { apiPWM(); });
    server_.onNotFound([this]() {
            server_.send(404, "text/plain", "Not found");
    });
    server_.begin();
    Serial.println("Web: http://192.168.4.1 (open Wi-Fi, no login)");
}

void WebPortal::tick() { server_.handleClient(); }
