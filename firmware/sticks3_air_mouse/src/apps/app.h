#pragma once
#include <cstdint>
#include <ArduinoJson.h>
#include "../ble_link.h"

namespace device_app {
void enter();
void tick(uint32_t now);
void key1(bool down);
void message(JsonObject obj);
}
