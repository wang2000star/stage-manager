#include "motion.h"
#include <dcomp.h>
namespace motion {
DWORD WINAPI Clock::run(void *arg) {
    auto &clock = *static_cast<Clock *>(arg);
    HANDLE wake[] = {clock.stop, clock.need};
    while (WaitForMultipleObjects(2, wake, FALSE, INFINITE) == WAIT_OBJECT_0 + 1) {
        DWORD status = DCompositionWaitForCompositorClock(0, nullptr, 48);
        if (status != 0 && WaitForSingleObject(clock.stop, 15) != WAIT_TIMEOUT) break;
        if (!PostMessageW(clock.owner, frame, 0, 0)) break;
    }
    return 0;
}
void Clock::request(HWND window) {
    if (queued) return;
    if (!owner) {
        owner = window;
        need = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (need && stop) worker = CreateThread(nullptr, 0, run, this, 0, nullptr);
    }
    if (worker)
        queued = SetEvent(need) != FALSE;
    else
        queued = SetTimer(owner, fallback, 16, nullptr) != 0;
}
void Clock::received() {
    if (!worker) KillTimer(owner, fallback);
    queued = false;
}
void Clock::close() {
    if (worker) {
        SetEvent(stop);
        WaitForSingleObject(worker, INFINITE);
        CloseHandle(worker);
    }
    if (stop) CloseHandle(stop);
    if (need) CloseHandle(need);
}
static LRESULT CALLBACK overlayProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_NCHITTEST) return HTTRANSPARENT;
    if (m == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    if (m == WM_ERASEBKGND) return 1;
    if (m == WM_CLOSE) return 0;
    return DefWindowProcW(h, m, w, l);
}
static HWND makeHost() {
    WNDCLASSW wc{};
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"SideStage.Transition";
    wc.lpfnWndProc = overlayProc;
    if (!RegisterClassW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return nullptr;
    auto h =
        CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP | WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW |
                            WS_EX_NOACTIVATE | WS_EX_TOPMOST,
                        wc.lpszClassName, L"", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, wc.hInstance, nullptr);
    if (h) {
        if (!SetLayeredWindowAttributes(h, 0, 255, LWA_ALPHA)) {
            DestroyWindow(h);
            return nullptr;
        }
        BOOL on = TRUE;
        DwmSetWindowAttribute(h, DWMWA_TRANSITIONS_FORCEDISABLED, &on, sizeof on);
        DWM_WINDOW_CORNER_PREFERENCE corners = DWMWCP_DONOTROUND;
        DwmSetWindowAttribute(h, DWMWA_WINDOW_CORNER_PREFERENCE, &corners, sizeof corners);
    }
    return h;
}
void Transition::Image::reset() {
    if (thumb) DwmUnregisterThumbnail(thumb);
    *this = {};
}
void Transition::Image::attach(HWND host, HWND window, RECT start, RECT end) {
    if (!window || IsRectEmpty(&start) || IsRectEmpty(&end)) return;
    if (FAILED(DwmRegisterThumbnail(host, window, &thumb))) return;
    source = window;
    from = start;
    to = end;
}
bool Transition::Image::draw(float p, float opacity, int bend) {
    if (!thumb) return false;
    auto mix = [p](LONG a, LONG b) { return a + std::lround((b - a) * p); };
    RECT r = {mix(from.left, to.left), mix(from.top, to.top), mix(from.right, to.right),
              mix(from.bottom, to.bottom)};
    OffsetRect(&r, 0, -(int)std::lround(4 * bend * p * (1 - p)));
    BYTE a = (BYTE)std::lround(255 * unit(opacity));
    if (a == alpha && EqualRect(&r, &position)) return true;
    position = r;
    alpha = a;
    DWM_THUMBNAIL_PROPERTIES props{};
    props.dwFlags = DWM_TNP_RECTDESTINATION | DWM_TNP_OPACITY | DWM_TNP_VISIBLE;
    props.rcDestination = r;
    props.opacity = a;
    props.fVisible = a > 0;
    if (FAILED(DwmUpdateThumbnailProperties(thumb, &props))) {
        reset();
        return false;
    }
    return true;
}
void Transition::start(HWND oldWindow, HWND newWindow, RECT oldBounds, RECT newBounds, RECT slot,
                       RECT landing, RECT work, int arc, double duration) {
    auto local = [work](RECT r) {
        OffsetRect(&r, -work.left, -work.top);
        return r;
    };
    // Preserve the current trajectory on a rapid A -> B -> A reversal.
    RECT leaveFrom = local(oldBounds), enterFrom = local(slot);
    if (running()) {
        if (oldWindow && entering.source == oldWindow && entering.alpha > 130) leaveFrom = entering.position;
        if (newWindow && leaving.source == newWindow && leaving.alpha > 80) enterFrom = leaving.position;
    }
    leaving.reset();
    entering.reset();
    if (!host) host = makeHost();
    if (!host) {
        span = 0;
        return;
    }
    leaving.attach(host, oldWindow, leaveFrom, local(landing));
    entering.attach(host, newWindow, enterFrom, local(newBounds));
    if (!leaving.thumb && !entering.thumb) {
        cancel();
        return;
    }
    bend = arc;
    span = duration;
    epoch = now();
    if (!step(epoch)) return;
    SetWindowPos(host, HWND_TOPMOST, work.left, work.top, work.right - work.left, work.bottom - work.top,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW | SWP_NOSENDCHANGING);
}
bool Transition::step(double time) {
    if (!running()) return false;
    auto t = unit((time - epoch) / span);
    if (t >= 1) {
        cancel();
        return false;
    }
    // The outgoing window folds towards its slot; let the real foreground take over early.
    float out = smooth(unit(t * 1.12));
    bool alive = leaving.draw(out, 1 - smooth(unit((t - .46) / .48)), bend);
    auto in = ease(t);
    float opacity = (1.f - smooth(unit((t - .34) / .65))) * (.84f + .16f * t);
    alive |= entering.draw(in, opacity, -bend / 2);
    if (!alive) cancel();
    return alive;
}
void Transition::cancel() {
    if (host && span > 0) ShowWindow(host, SW_HIDE);
    leaving.reset();
    entering.reset();
    span = 0;
}
void Transition::close() {
    cancel();
    if (host) DestroyWindow(host);
    host = nullptr;
}
} // namespace motion
