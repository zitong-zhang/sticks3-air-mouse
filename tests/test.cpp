#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <vector>
#include "core/air_mouse.h"
#include "core/bitmap_text.h"
static int fails = 0;
#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); ++fails; } } while (0)

void test_mouse_tilt() {
    using namespace air_mouse;
    Tilt t;
    for (int i=0; i<100; ++i) t.sample(.42f, 0, .91f, 10);
    CHECK(!t.ready);  // 进入时必须先放平
    t.sample(0, 0, 0, 10);
    t.sample(NAN, 0, 1, 10);
    t.sample(0, 0, 1, 150);
    CHECK(!t.ready);
    t.sample(Tilt::kFlatX, Tilt::kFlatY, .99562f, 10);
    CHECK(t.ready);
    t.sample(0, .5f, .866f, 10);
    CHECK(t.ready);
    t.sample(1, 0, 0, 10);
    CHECK(!t.ready);
    t.sample(0, .5f, .866f, 10);
    CHECK(!t.ready);
    t.sample(0, 0, 1, 10);
    CHECK(t.ready);
    t.sample(0, 0, -1, 10);
    CHECK(!t.ready);
    Controller c;
    CHECK(c.point(100, t, .5f, .5f, 10).action == Action::none);
}

void test_mouse_gyro() {
    using namespace air_mouse;
    for (int sign : {-1, 1}) {
        Tilt tilt;
        tilt.sample(Tilt::kFlatX, Tilt::kFlatY, .996f, 10);
        Controller c;
        Motion sensor;
        int travel = 0;
        for (int i=0; i<100; ++i) {
            sensor.sample(Tilt::kFlatX, .996f, 0, 0, -sign * 20.f, 10);
            const auto e = c.point(100 + i*10, tilt, sensor.dx, sensor.dy, 10);
            CHECK(e.y == 0 && e.x * sign >= 0);
            travel += e.x;
        }
        CHECK(travel * sign > 350 && travel * sign < 380);
        for (int i=0; i<80; ++i) {
            sensor.sample(0, 1, 0, 0, 0, 10);
            const auto e = c.point(1100 + i*10, tilt, sensor.dx, sensor.dy, 10);
            if (i >= 10) CHECK(e.action == Action::none);
        }

        // 抬压 2 度即可起步，停手第一帧就停，保持大倾角也不会继续走。
        int vertical = 0;
        for (int i=0; i<10; ++i) {
            sensor.sample(0, 1, sign * 20.f, 0, 0, 10);
            const auto e = c.point(2000 + i*10, tilt, sensor.dx, sensor.dy, 10);
            CHECK(e.x == 0 && e.y * sign >= 0);
            vertical += e.y;
        }
        CHECK(vertical * sign > 30 && vertical * sign < 50);
        for (int i=0; i<100; ++i) {
            tilt.sample(0, sign * .5f, .866f, 10);
            sensor.sample(0, .866f, i%2 ? .8f : -.8f, 0, 0, 10);
            CHECK(tilt.ready && sensor.dy == 0);
            CHECK(c.point(2100+i*10, tilt, sensor.dx, sensor.dy, 10).action == Action::none);
        }
        // 快速反向不能带入上一次的方向。侧倾时水平转腕不应导致上下移动。
        sensor.sample(0, 1, sign * 60.f, 0, 0, 10);
        CHECK(sensor.dy * sign > 0);
        sensor.sample(0, 1, -sign * 20.f, 0, 0, 10);
        CHECK(sensor.dy * sign < 0);
        sensor = {};
        sensor.sample(.5f, .866f, sign * 10.f, 0, sign * 17.32f, 10);
        CHECK(sensor.dx * sign < 0 && !sensor.dy);
        sensor = {};
        sensor.sample(0, 1, sign * 20.f, 0, -sign * 20.f, 10);
        CHECK(sensor.dx * sign > 0 && sensor.dy * sign > 0);
        CHECK(c.point(3200, tilt, .3f, .3f, 0).action == Action::none);
        CHECK(c.point(3210, tilt, .3f, .3f, 100).action == Action::none);
        c = {};  // 单独测限幅，不带入前面反方向移动剩下的不足一点的位移。
        const auto fast = c.point(3220, tilt, sign * 40, sign * 40, 20);
        CHECK(fast.x == sign * 512 && fast.y == sign * 512);
        CHECK(c.point(3230, tilt, 0, 0, 10).action == Action::none);
    }
}

void test_mouse_triple_click() {
    using namespace air_mouse;
    Controller c;
    auto twice = [&](uint32_t start) {
        for (int i=0; i<2; ++i) {
            const uint32_t press = start + 150*i;
            CHECK(c.key(true, press).action == Action::none);
            CHECK(c.key(false, press+50).action == Action::none);
            CHECK(c.tick(press+100).action == Action::none);
        }
    };
    twice(100);
    CHECK(c.key(true, 570).action == Action::none);  // 间隔刚好 270ms
    CHECK(c.tick(610).action == Action::none);
    CHECK(c.key(false, 620).action == Action::fn);
    CHECK(c.key(false, 621).action == Action::none);
    CHECK(c.tick(1000).action == Action::none);
    twice(1100);
    CHECK(c.key(true, 1571).action == Action::right);  // 超时，第三击算下一组
    CHECK(c.key(false, 1620).action == Action::none);
    CHECK(c.tick(1900).action == Action::left);
    twice(2000);
    CHECK(c.key(true, 2300).action == Action::none);
    CHECK(c.key(false, 3000).action == Action::windows);  // 第三下长按
    CHECK(c.tick(3400).action == Action::none);
    twice(3500);
    c = {};  // 断线或切页
    CHECK(c.tick(4200).action == Action::none);
    twice(UINT32_MAX - 250);
    CHECK(c.key(true, 50).action == Action::none);
    CHECK(c.key(false, 100).action == Action::fn);
    CHECK(c.tick(400).action == Action::none);
}

void test_air_mouse() {
    using namespace air_mouse;
    Motion sensor;
    sensor.sample(0, 1, 0, 0.5f, -1, 10);
    CHECK(!sensor.dx && !sensor.dy);
    sensor.sample(0, 1, 0, -20, -30, 10);
    CHECK(sensor.dx > 0 && !sensor.dy && sensor.scrollDegrees < 0);
    sensor.sample(0, 1, 0, -20, -30, 200);
    CHECK(!sensor.dx && !sensor.dy);
    sensor = {};
    sensor.sample(1, 0, 30, 20, 0, 10);
    CHECK(sensor.dx < 0 && !sensor.dy && sensor.scrollDegrees > 0);
    Controller c;
    Tilt tilt;
    tilt.ready = true;
    CHECK(c.point(100, tilt, .4f, .4f, 10).x > 0);
    c.key(true, 200);
    CHECK(c.point(210, tilt, .4f, .4f, 10).action == Action::none);
    CHECK(c.key(false, 280).action == Action::none);
    CHECK(c.point(320, tilt, .4f, .4f, 10).action == Action::none);
    CHECK(c.tick(550).action == Action::none);
    CHECK(c.tick(551).action == Action::left);
    CHECK(c.tick(560).action == Action::none);
    c.key(true, 600);
    c.key(false, 670);
    c.key(true, 900);
    CHECK(c.tick(980).action == Action::none);
    CHECK(c.key(false, 990).action == Action::none);
    CHECK(c.point(1150, tilt, .4f, .4f, 10).action == Action::none);
    CHECK(c.tick(1260).action == Action::none);
    CHECK(c.tick(1261).action == Action::right);
    CHECK(c.tick(1400).action == Action::none);
    c.key(true, 1500);
    c.gestureMotion(1600, 0, 4);
    CHECK(c.gestureMotion(1610, 1, -1).y > 0);
    CHECK(c.gestureMotion(1620, -14, .5f).action == Action::scroll);
    CHECK(c.key(false, 3400).action == Action::none);
    for (int sign : {-1, 1}) {
        c.key(true, 3600);
        CHECK(c.gestureMotion(3700, 8 * sign, 1).action == Action::none);
        CHECK(c.gestureMotion(3800, 5 * sign, 1).action == (sign == 1 ? Action::next : Action::previous));
        CHECK(c.gestureMotion(3900, -30 * sign, 1).action == Action::none);
        CHECK(c.key(false, 4400).action == Action::none);
    }
    c.key(true, 5000);
    CHECK(c.mode(5649) == Mode::hold);
    CHECK(c.key(false, 5650).action == Action::windows);
    c.key(true, 6000);
    CHECK(c.mode(7599) == Mode::windows);
    CHECK(c.key(false, 7600).action == Action::desktop);
    c.key(true, 8000);
    c.key(false, 8050);
    c = {};   // 切页或断开，不能补发左键
    CHECK(c.tick(9000).action == Action::none);
    c.key(true, UINT32_MAX - 100);
    c.key(false, UINT32_MAX - 40);
    CHECK(c.tick(240).action == Action::left);
    for (const char* p = "请放平屏幕朝上口朝向电脑空中鼠标蓝牙未连接等待电脑请先绑定授权按住移动滚动中继续横移松手看窗口桌面就绪隐私与安全性辅助功能确认这台设备设置完成后自动单击双三上下左右键页面切换静止全部显示"; *p;)
        CHECK(bitmap_text::find(kFontCodepoints, kFontCount, utf8::next(p)) >= 0);
}

int main() {
    test_mouse_tilt();
    test_mouse_gyro();
    test_mouse_triple_click();
    test_air_mouse();
    printf("%d failures\n", fails);
    return fails ? 1 : 0;
}
