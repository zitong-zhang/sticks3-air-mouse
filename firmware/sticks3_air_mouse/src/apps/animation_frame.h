#pragma once
#include <M5Unified.h>
#include <esp32-hal-psram.h>
#include "../ui.h"

// 使用一张 240×135 的画布。分配失败时直接画屏幕。
class AnimationFrame {
    lgfx::v1::LGFX_Sprite canvas;
    bool ready = false;
public:
    void begin() {
        canvas.setPsram(psramFound());
        canvas.setColorDepth(16);
        ready = canvas.createSprite(ui::kWidth, ui::kHeight) != nullptr;
        if (!ready) Serial.println("animation: no canvas, drawing to screen");
    }
    lgfx::v1::LGFXBase& target() {
        if (ready) return canvas;
        return M5.Display;
    }
    void show() {
        if (ready) canvas.pushSprite(&M5.Display, 0, 0);
    }
    void end() {
        canvas.deleteSprite();
        ready = false;
    }
};
