// Use the shipping clock and interpolator with an invisible message-only destination.
#include "../src/motion.h"
#include <cstdio>
#include <vector>
namespace {
// At every possible integer millisecond in a pixel move, continue forward
// and reverse direction. Neither path should overshoot or leave the track running.
bool positions() {
    int trials = 0;
    for (int hz : {60, 90, 120, 144, 165, 240}) {
        for (int ms : {115, 155, 180, 190, 195}) {
            for (int step = 1; step < ms; ++step) {
                motion::Track track;
                track.jump(20);
                track.move(180, 0, ms);
                track.step(step);
                for (float dest : {-80.f, 400.f}) {
                    auto next = track;
                    next.move(dest, step, ms);
                    if (std::abs(next.value - track.value) > .01f) return false;
                    auto low = std::min(track.value, dest);
                    auto high = std::max(track.value, dest);
                    for (int i = 1; i <= 2 * hz; ++i) {
                        auto previous = next.value;
                        auto more = next.step(step + i * 1000.0 / hz);
                        if (!std::isfinite(next.value) || !std::isfinite(next.velocity) ||
                            next.value < low - .01f || next.value > high + .01f ||
                            std::abs(dest - next.value) > std::abs(dest - previous) + .01f)
                            return false;
                        if (!more) break;
                    }
                    if (next.value != dest || next.velocity || next.span) return false;
                    ++trials;
                }
            }
        }
    }
    motion::Track still;
    still.move(100.f, 1, 0);
    if (still.value != 100.f || still.span || still.step(2)) return false;
    std::printf("PASS %d pixel track retargets and zero-duration stop\n", trials);
    return true;
}
bool frameMessage(HWND w, DWORD timeout, bool &fallback) {
    const auto deadline = GetTickCount64() + timeout;
    for (;;) {
        MSG msg{};
        while (PeekMessageW(&msg, w, 0, 0, PM_REMOVE)) {
            if (msg.message == motion::Clock::frame) return true;
            if (msg.message == WM_TIMER && msg.wParam == motion::Clock::fallback) {
                fallback = true;
                return true;
            }
            DispatchMessageW(&msg);
        }
        auto now = GetTickCount64();
        if (now >= deadline) return false;
        if (MsgWaitForMultipleObjectsEx(0, nullptr, static_cast<DWORD>(deadline - now),
                                        QS_ALLINPUT, MWMO_INPUTAVAILABLE) == WAIT_FAILED)
            return false;
    }
}
bool clockCheck(HWND w) {
    motion::Clock clock;
    int timers = 0;
    constexpr int samples = 120, runs = 5;
    std::vector<double> intervals;
    bool timer = false;
    for (int run = 0; run < runs; ++run) {
        double last = 0;
        for (int i = 0; i <= samples; ++i) {
            // Multiple animations share a single pending frame.
            for (int repeat = 0; repeat < 8; ++repeat) clock.request(w);
            if (!frameMessage(w, 1500, timer)) {
                clock.close();
                return false;
            }
            auto now = motion::now();
            clock.received();
            if (timer) ++timers;
            timer = false;
            if (last > 0) intervals.push_back(now - last);
            last = now;
        }
        // The clock should sleep once it has delivered the last requested frame.
        if (frameMessage(w, 150, timer)) {
            clock.close();
            return false;
        }
    }
    clock.close();
    std::sort(intervals.begin(), intervals.end());
    auto percentile = [&](size_t p) { return intervals[(intervals.size() * p - 1) / 100]; };
    std::printf("PASS n=%zu callback intervals, median=%.3f p95=%.3f p99=%.3f max=%.3f ms, timers=%d\n",
                intervals.size(), percentile(50), percentile(95), percentile(99), intervals.back(), timers);
    return true;
}
} // namespace
int main() {
    if (!positions()) return 1;
    auto w = CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, nullptr, nullptr);
    if (!w) return 2;
    bool passed = clockCheck(w);
    DestroyWindow(w);
    return passed ? 0 : 3;
}
