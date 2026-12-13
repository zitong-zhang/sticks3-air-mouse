#pragma once
#include <cmath>
#include <cstdint>

namespace air_mouse {
enum class Action { none, move, left, right, scroll, previous, next, windows, desktop, fn };
struct Event {
    Action action = Action::none;
    int x = 0, y = 0;
};
enum class Mode { point, hold, scroll, swipe, switched, windows, desktop };
constexpr uint32_t kClickGapMs = 270, kWindowsMs = 650, kDesktopMs = 1600;

// 进入鼠标页或翻面后先放平。就绪后，保持任意正常倾角都不会持续移动。
// 2026-12-14，8 组各 80 次，平均为 (-0.00122, 0.00984, 0.99562) g。
struct Tilt {
    static constexpr float kFlatX = -.00122f, kFlatY = .00984f;
    static constexpr float kLevelDegrees = 6.f;
    bool ready = false;

    void sample(float ax, float ay, float az, uint32_t dt) {
        ax -= kFlatX;
        ay -= kFlatY;
        const float g2 = ax*ax + ay*ay + az*az;
        if (!dt || dt > 100 || !std::isfinite(g2) || g2 < .64f || g2 > 1.44f) return;
        // 竖起或翻面后先暂停，放平再恢复，防止拿起设备时把光标推到屏幕边缘。
        if (az < .6f) ready = false;
        if (ready || az < .6f) return;
        constexpr float degrees = 57.29578f;
        const float horizontal = std::atan2(ax, az) * degrees;
        const float vertical = std::atan2(ay, std::sqrt(ax*ax + az*az)) * degrees;
        ready = std::fabs(horizontal) <= kLevelDegrees && std::fabs(vertical) <= kLevelDegrees;
    }
};

// USB 口朝前、屏幕朝上时，右转是 gz 负，抬起 USB 端是 gx 负。
// 按住 K1 时仍用原来的 gy 做滚动手势，和指针的上下移动分别处理。
struct Motion {
    float upX = 0, upZ = 0;
    float vx = 0, vy = 0, scrollRate = 0;
    float dx = 0, dy = 0, scrollDegrees = 0;
    void reset() { vx = vy = scrollRate = dx = dy = scrollDegrees = 0; }

    static float quiet(float speed) {
        constexpr float threshold = 1.6f;
        if (std::fabs(speed) <= threshold) return 0;
        return speed > 0 ? speed - threshold : speed + threshold;
    }
    void sample(float ax, float az, float gx, float gy, float gz, uint32_t dt) {
        if (!dt || dt > 70 || !std::isfinite(ax + az + gx + gy + gz)) {
            reset();
            return;
        }
        const float a = upX == 0 && upZ == 0 ? 1.f : .10f;
        upX += a * (ax - upX);
        upZ += a * (az - upZ);
        const float norm = std::sqrt(upX * upX + upZ * upZ);
        if (norm < .25f) {
            reset();
            return;
        }
        const float blend = dt / (dt + 17.f);
        vx += blend * (-(gx * upX + gz * upZ) / norm - vx);
        // 与水平转腕轴正交，侧倾着左右转时也尽量不带出上下位移。
        const float pitch = (gx * upZ - gz * upX) / norm;
        // 手停或反向时清空旧速度，不让平滑滤波继续推着光标走。
        if (quiet(pitch) == 0) vy = 0;
        else {
            if (pitch * vy < 0) vy = 0;
            vy += blend * (pitch - vy);
        }
        scrollRate += blend * (gy - scrollRate);
        dx = quiet(vx) * dt * .001f;
        dy = quiet(vy) * dt * .001f;
        scrollDegrees = quiet(scrollRate) * dt * .001f;
    }
};

struct Controller {
    bool down = false;
    uint8_t pendingClicks = 0;
    uint32_t pressedAt = 0, releasedAt = 0;
    Mode gesture = Mode::hold;
    float travelX = 0, travelY = 0, remainderX = 0, remainderY = 0;

    Mode mode(uint32_t now) const {
        if (!down) return Mode::point;
        if (gesture != Mode::hold) return gesture;
        if (now - pressedAt >= kDesktopMs) return Mode::desktop;
        if (now - pressedAt >= kWindowsMs) return Mode::windows;
        return Mode::hold;
    }

    Event tick(uint32_t now) {
        if (!down && pendingClicks && now - releasedAt > kClickGapMs) {
            const Action action = pendingClicks == 1 ? Action::left : Action::right;
            pendingClicks = 0;
            return {action};
        }
        return {};
    }

    Event key(bool pressed, uint32_t now) {
        if (pressed == down) return {};
        if (pressed) {
            Event overdue = tick(now);
            down = true;
            pressedAt = now;
            gesture = Mode::hold;
            travelX = travelY = remainderX = remainderY = 0;
            return overdue;
        }
        const Mode result = mode(now);
        down = false;
        releasedAt = now;
        if (result == Mode::hold && now - pressedAt < 400) {
            // 单击、双击要等下一次按下的时间窗结束，三击只发一次 Fn。
            if (++pendingClicks < 3) return {};
            pendingClicks = 0;
            return {Action::fn};
        }
        pendingClicks = 0;
        if (result == Mode::windows) return {Action::windows};
        if (result == Mode::desktop) return {Action::desktop};
        return {};
    }

    // 一次按住只锁定一种手势。上下连续滚动，横向一次最多切一个空间。
    Event gestureMotion(uint32_t now, float dx, float dy) {
        if (down) {
            if (now - pressedAt < 50 || gesture == Mode::switched) return {};
            travelX += dx;
            travelY += dy;
            if (gesture == Mode::hold) {
                if (std::fabs(travelX) < 3 && std::fabs(travelY) < 3) return {};
                gesture = std::fabs(travelX) > std::fabs(travelY) ? Mode::swipe : Mode::scroll;
                travelY = 0;
            }
            if (gesture == Mode::swipe && std::fabs(travelX) >= 12) {
                gesture = Mode::switched;
                return {travelX < 0 ? Action::previous : Action::next};
            }
            if (gesture == Mode::scroll) {
                const int pixels = static_cast<int>(-travelY * 19);
                travelY += pixels / 19.f;
                if (pixels) return {Action::scroll, 0, pixels};
            }
            return {};
        }
        return {};
    }

    // 两轴独立按转速调节，抬压不会改变水平转腕的增益。
    static float displacement(float degrees, uint32_t dt, float scale) {
        const float rate = std::fabs(degrees) * 1000.f / dt;
        const float gain = 12.f + std::fmin(27.f, rate * .45f);
        // Mac 桥只接受每轴不超过 512 的位移。
        return std::fmax(-512.f, std::fmin(512.f, degrees * gain * scale));
    }

    Event point(uint32_t now, const Tilt& tilt, float yawDegrees, float pitchDegrees, uint32_t gyroMs) {
        // 点击判定期间冻结指针，按键引起的小抖动不改变落点。
        if (!tilt.ready || down || pendingClicks || now - releasedAt < 85) return {};
        if (!gyroMs || gyroMs > 70) return {};
        remainderX += displacement(yawDegrees, gyroMs, 1.f);
        // 抬压的舒适行程较短，纵向稍微放大。
        remainderY += displacement(pitchDegrees, gyroMs, 1.1f);
        const int x = static_cast<int>(remainderX), y = static_cast<int>(remainderY);
        remainderX -= x;
        remainderY -= y;
        if (x || y) return {Action::move, x, y};
        return {};
    }
};
}  // namespace air_mouse
