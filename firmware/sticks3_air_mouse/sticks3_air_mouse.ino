#include <M5Unified.h>
#include "src/apps/app.h"

void received(std::string line) {
    JsonDocument doc;
    if (deserializeJson(doc, line)) return;
    JsonObject obj = doc.as<JsonObject>();
    const char* type = obj["t"] | "";
    if (!strcmp(type, "mouse_id")) Serial.printf("mouse_id %s\n", obj["v"] | "");
    if (!strcmp(type, "mouse_status")) device_app::message(obj);
}

void connected(bool online) {
    if (online) ble_link::sendLine(R"({"t":"app","v":"mouse"})");
    JsonDocument doc;
    doc["t"] = "link";
    doc["v"] = online ? "connected" : "disconnected";
    device_app::message(doc.as<JsonObject>());
}

void setup() {
    auto cfg = M5.config();
    cfg.serial_baudrate = 115200;
    M5.begin(cfg);
    M5.Display.setRotation(1);
    ble_link::begin("sticks3-mouse", received, connected);
    device_app::enter();
}

void loop() {
    M5.update();
    ble_link::loop();
    device_app::tick(millis());
    if (M5.BtnA.wasPressed()) device_app::key1(true);
    if (M5.BtnA.wasReleased()) device_app::key1(false);
    delay(10);
}
