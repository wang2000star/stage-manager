#pragma once
#include <windows.h>
#include <dwmapi.h>
#include <algorithm>
#include <cmath>
#include <chrono>

namespace motion {
inline double now() {
    using namespace std::chrono;
    return duration<double, std::milli>(steady_clock::now().time_since_epoch()).count();
}
inline float unit(double x) { return (float)std::clamp(x, 0., 1.); }
inline float smooth(float t) { return t * t * (3 - 2 * t); }
inline float ease(float t) { return 1 - (1 - t) * (1 - t) * (1 - t) * (1 + 1.5f * t); }

// Retarget from the actual position, carrying velocity when it points toward the new goal.
struct Track {
    float start = 0, value = 0, goal = 0, slope = 0, velocity = 0;
    double epoch = 0, span = 0;
    void jump(float to) { *this = {to, to, to}; }
    bool step(double time) {
        if (span <= 0) return false;
        auto t = unit((time - epoch) / span);
        if (t >= 1) {
            jump(goal);
            return false;
        }
        auto d = goal - start;
        value = start + d * smooth(t) + slope * t * (1 - t) * (1 - t);
        velocity = (float)((d * 6 * t * (1 - t) + slope * (1 - t) * (1 - 3 * t)) / span);
        return true;
    }
    void move(float to, double time, double ms) {
        if (ms <= 0) {
            jump(to);
            return;
        }
        if (to == goal) return;
        step(time);
        if (std::abs(to - value) < .4f) {
            jump(to);
            return;
        }
        start = value;
        goal = to;
        epoch = time;
        span = ms;
        float diff = to - start;
        slope = diff * std::clamp((float)(velocity * ms / diff), 0.f, 2.7f);
    }
};

// One outstanding request at most. The UI thread never waits for a compositor tick.
class Clock {
    HWND owner = nullptr;
    HANDLE worker = nullptr, need = nullptr, stop = nullptr;
    bool queued = false;
    static DWORD WINAPI run(void *arg);

  public:
    static constexpr UINT frame = WM_APP + 5;
    static constexpr UINT_PTR fallback = 15;
    void request(HWND window);
    void received();
    void close();
};

// Temporary, input-transparent DWM destination. Nothing is read back to system memory.
class Transition {
    struct Image {
        HTHUMBNAIL thumb = nullptr;
        HWND source = nullptr;
        RECT from{}, to{}, position{};
        BYTE alpha = 0;
        void reset();
        bool draw(float p, float opacity, int bend);
        void attach(HWND host, HWND window, RECT start, RECT end);
    } leaving, entering;
    HWND host = nullptr;
    double epoch = 0, span = 0;
    int bend = 0;

  public:
    void start(HWND oldWindow, HWND newWindow, RECT oldBounds, RECT newBounds, RECT slot, RECT landing,
               RECT work, int arc, double duration);
    bool step(double time);
    void cancel();
    void close();
    bool running() const { return span > 0; }
};
} // namespace motion
