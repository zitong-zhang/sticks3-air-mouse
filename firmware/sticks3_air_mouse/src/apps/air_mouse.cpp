#include "app.h"
#include "animation_frame.h"
#include "../core/air_mouse.h"

namespace device_app {
using namespace air_mouse;
enum class Link { offline, waiting, unpaired, permission, ready };
Link linkState = Link::offline;
Controller control;
Motion motion;
Tilt tilt;
AnimationFrame frame;
bool entered = false;
uint32_t lastSample = 0, lastGyro = 0, lastRequest = 0, lastFeedback = 0;
const char* feedback = nullptr;
Mode drawn = Mode::point;

const char* status(Mode mode) {
    switch (linkState) {
        case Link::offline: return "蓝牙未连接";
        case Link::waiting: return "等待电脑";
        case Link::unpaired: return "请先绑定";
        case Link::permission: return "请授权";
        case Link::ready: break;
    }
    if (!tilt.ready) return "请放平";
    if (feedback) return feedback;
    switch (mode) {
        case Mode::hold: return "按住移动";
        case Mode::scroll: return "滚动中";
        case Mode::swipe: return "继续横移";
        case Mode::switched: return "请松手";
        case Mode::windows: return "松手看窗口";
        case Mode::desktop: return "松手看桌面";
        default: return "就绪";
    }
}

void draw(uint32_t now) {
    drawn = control.mode(now);
    auto& c = frame.target();
    c.fillScreen(TFT_BLACK);
    const bool ready = linkState == Link::ready;
    const uint16_t accent = ready ? TFT_CYAN : TFT_YELLOW;
    c.fillTriangle(9, 9, 14, 31, 27, 21, accent);
    c.drawLine(17, 21, 24, 31, accent);
    c.drawLine(18, 21, 25, 31, accent);
    ui::text(c, "空中鼠标", 35, 7, TFT_WHITE, 2);
    const char* label = status(drawn);
    ui::text(c, label, 230 - ui::textWidth(label), 13, accent);
    c.drawFastHLine(10, 38, 220, TFT_DARKGREY);
    if (linkState == Link::permission || linkState == Link::unpaired) {
        ui::text(c, "Mac 端 sticks3-mouse", 12, 50, TFT_WHITE);
        ui::text(c, linkState == Link::permission ? "隐私与安全性 > 辅助功能" : "请在电脑上确认这台设备", 12, 77, accent);
        ui::text(c, "设置完成后自动连接", 12, 104, TFT_LIGHTGREY);
    } else if (ready && !tilt.ready) {
        ui::text(c, "屏幕朝上放平", 48, 55, TFT_WHITE, 2);
        ui::text(c, "USB 口朝向电脑", 78, 98, accent);
    } else {
        const char* keys[] = {"单击 / 双击", "三击", "按住上下移", "按住左右移", "静止按住"};
        const char* values[] = {"左键 / 右键", "Fn", "滚动页面", "切换桌面", "窗口 > 桌面"};
        for (int i = 0; i < 5; ++i) {
            ui::text(c, keys[i], 12, 44 + i*18, TFT_LIGHTGREY);
            ui::text(c, values[i], 147, 44 + i*18, TFT_WHITE);
        }
    }
    frame.show();
}

void emit(Event event, uint32_t now) {
    if (linkState != Link::ready || event.action == Action::none) return;
    const bool continuous = event.action == Action::move || event.action == Action::scroll;
    if (continuous && ble_link::busy()) return;   // 堵住时舍弃相对位移，避免补发旧动作
    const char* names[] = {"", "move", "left", "right", "scroll", "previous", "next", "windows", "desktop", "fn"};
    const char* labels[] = {"", "", "左击", "右击", "", "上一桌面", "下一桌面", "全部窗口", "显示桌面", "Fn"};
    const int i = static_cast<int>(event.action);
    char json[94];
    snprintf(json, sizeof(json), "{\"t\":\"mouse\",\"v\":\"%s\",\"x\":%d,\"y\":%d}", names[i], event.x, event.y);
    ble_link::sendLine(json);
    if (!continuous) {
        feedback = labels[i];
        lastFeedback = now;
        Serial.printf("mouse: %s\n", names[i]);
        draw(now);
    }
}

void reset(Link state) {
    linkState = state;
    feedback = nullptr;
    control = {};
    motion = {};
    tilt = {};
    lastSample = lastGyro = millis();
    if (entered) draw(lastSample);
}

void requestStatus() {
    ble_link::sendLine(R"({"t":"mouse_ready"})");
    lastRequest = millis();
}

void enter() {
    frame.begin();
    entered = true;
    reset(ble_link::connected() ? Link::waiting : Link::offline);
    if (linkState == Link::waiting) requestStatus();
}
void leave() {
    entered = false;
    reset(Link::offline);
    frame.end();
}

void tick(uint32_t now) {
    if (linkState == Link::waiting && now - lastRequest >= 2000) requestStatus();
    if (linkState != Link::ready) return;
    emit(control.tick(now), now);
    if ((feedback && now - lastFeedback >= 450) || drawn != control.mode(now)) {
        feedback = nullptr;
        draw(now);
    }
    const auto sensors = M5.Imu.update();
    const auto& d = M5.Imu.getImuData();
    if (sensors & m5::IMU_Class::sensor_mask_accel) {
        const uint32_t dt = now - lastSample;
        lastSample = now;
        const bool wasReady = tilt.ready;
        tilt.sample(d.accel.x, d.accel.y, d.accel.z, dt);
        if (wasReady != tilt.ready) {
            control = {};
            motion.reset();
            lastGyro = now;
            feedback = nullptr;
            Serial.printf("mouse: %s\n", tilt.ready ? "level ready" : "paused");
            draw(now);
        }
    }
    if (!tilt.ready) return;
    if (sensors & m5::IMU_Class::sensor_mask_gyro) {
        const uint32_t gyroMs = now - lastGyro;
        lastGyro = now;
        motion.sample(d.accel.x, d.accel.z, d.gyro.x, d.gyro.y, d.gyro.z, gyroMs);
        if (control.down) emit(control.gestureMotion(now, motion.dx, motion.scrollDegrees), now);
        else emit(control.point(now, tilt, motion.dx, motion.dy, gyroMs), now);
    }
}

void key1(bool down) {
    if (linkState != Link::ready || !tilt.ready) return;
    const uint32_t now = millis();
    motion.reset();
    feedback = nullptr;
    emit(control.key(down, now), now);
    if (!feedback && drawn != control.mode(now)) draw(now);
}

void message(JsonObject obj) {
    if (!entered) return;
    const char* type = obj["t"] | "";
    const char* value = obj["v"] | "";
    if (!strcmp(type, "link")) {
        reset(ble_link::connected() ? Link::waiting : Link::offline);
        if (linkState == Link::waiting) requestStatus();
    } else if (!strcmp(type, "mouse_status") && ble_link::connected()) {
        reset(!strcmp(value, "ready") ? Link::ready : !strcmp(value, "unpaired") ? Link::unpaired : Link::permission);
    }
}
}  // namespace device_app
