#include "paint.h"
#include "language.h"
#include "motion.h"
#include <windowsx.h>
#include <imm.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <algorithm>
#include <cmath>
#include <vector>
#include <memory>
#include <utility>
#include <iterator>
#include <objidl.h>
#include <gdiplus.h>

namespace {
using ui::pick;
constexpr wchar_t panelClass[] = L"SideStage.Panel", testClass[] = L"SideStage.Sandbox",
                  tileClass[] = L"SideStage.Card";
constexpr wchar_t prefs[] = L"Software\\SideStage";
#ifndef PANEPLUME_STORE
constexpr wchar_t runPath[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
#endif
constexpr UINT trayEvent = WM_APP + 1, openPanel = WM_APP + 2, foregroundChanged = WM_APP + 3;
enum Clock : UINT_PTR { Sync = 1, Edge, Recheck, NativeReset };
constexpr int maxTiles = 6;
HINSTANCE instance;
HWND panel = nullptr;
View view;
bool sandbox = false, closing = false, menuActive = false, queued = false, trayOk = false,
     foregroundPosted = false;
std::vector<HWINEVENTHOOK> hooks;
HWINEVENTHOOK geometryHook = nullptr;
DWORD watchedThread = 0;
void watchForeground(HWND fg);
UINT taskbarCreated = 0;
DWORD ourPid = GetCurrentProcessId();
RECT work{}, screen{};
HMONITOR primary;
UINT dpi = 96;
int px(int n) { return scaled(n, dpi); }
void invalidate(HWND h) { InvalidateRect(h, nullptr, FALSE); }
void requestSync(UINT delay = 40) {
    if (!queued && !closing && panel) queued = SetTimer(panel, Sync, delay, nullptr) != 0;
}

struct Window {
    HWND h;
    DWORD pid, tid;
    std::wstring title, appPath;
    bool manual = false;
    HICON icon = nullptr;
    unsigned long long group;
    bool present = true, ours = false, excluded = false;
    bool knownMinimized = false, wantIconic = false;
    ULONGLONG quietSince = 0, restoringUntil = 0, customRestoreUntil = 0;
    int retries = 0;
    Window(HWND w, DWORD p, DWORD t, unsigned long long g) : h(w), pid(p), tid(t), group(g) {}
    Window(const Window &) = delete;
    ~Window();
    bool valid() const {
        DWORD p = 0;
        return GetWindowThreadProcessId(h, &p) == tid && p == pid;
    }
};
using Item = std::unique_ptr<Window>;
std::vector<Item> windows; // most recently used first
// ShowWindowAsync posts the request to a different thread. Hold the window-local
// flag until that thread has changed state, never across an idle session.
bool moving();
bool nativeTimer = false;
struct Diagnostics {
    unsigned armed = 0, cleared = 0, fallback = 0, external = 0, resetErrors = 0;
    bool reject = false;
} stats;

void clearNative(Window &w) {
    if (!w.quietSince) return;
    if (w.valid()) {
        BOOL on = FALSE;
        if (FAILED(DwmSetWindowAttribute(w.h, DWMWA_TRANSITIONS_FORCEDISABLED, &on, sizeof on))) {
            if (sandbox) stats.resetErrors++;
            ++w.retries;
            // A changed security boundary can revoke access. Keep cleanup pending for teardown.
            return;
        }
    }
    w.quietSince = 0;
    if (sandbox) stats.cleared++;
}
Window::~Window() {
    clearNative(*this);
    if (icon) DestroyIcon(icon);
}
void sweepNative(bool force = false) {
    auto now = GetTickCount64();
    bool pending = false;
    for (auto &item : windows) {
        Window &w = *item;
        if (!w.quietSince || (!force && w.retries >= 4)) continue;
        auto age = now - w.quietSince;
        if (force || !w.valid() || age >= 360 || (age >= 40 && !!IsIconic(w.h) == w.wantIconic))
            clearNative(w);
        pending |= w.quietSince != 0 && w.retries < 4;
    }
    if (!pending && nativeTimer) {
        KillTimer(panel, NativeReset);
        nativeTimer = false;
    }
}
// DWMWA_TRANSITIONS_FORCEDISABLED is documented as a setter. A successful
// read of TRUE belongs to the application. Never clear such a flag.
bool prepareNative(Window &w, bool minimize) {
    if (!view.nativeMotion) return true;
    if (!view.enabled || !view.preferStage || !moving() || closing || !w.valid()) return false;
    if ((sandbox && stats.reject) || w.retries >= 4) return false;
    if (!w.quietSince) {
        BOOL current = FALSE;
        HRESULT hr = DwmGetWindowAttribute(w.h, DWMWA_TRANSITIONS_FORCEDISABLED, &current, sizeof current);
        if (SUCCEEDED(hr) && current) return true;
        if (FAILED(hr) && hr != E_INVALIDARG) return false;
        if (!nativeTimer) nativeTimer = SetTimer(panel, NativeReset, 45, nullptr) != 0;
        if (!nativeTimer) return false;
        BOOL disable = TRUE;
        if (FAILED(DwmSetWindowAttribute(w.h, DWMWA_TRANSITIONS_FORCEDISABLED, &disable, sizeof disable)))
            return false;
        if (sandbox) stats.armed++;
    }
    w.quietSince = GetTickCount64();
    w.wantIconic = minimize;
    w.retries = 0;
    return true;
}

bool showManaged(Window &w, int command) {
    if (!w.valid()) return false;
    bool minimize = command == SW_SHOWMINNOACTIVE;
    bool quiet = prepareNative(w, minimize);
    bool sent = ShowWindowAsync(w.h, command) != FALSE;
    if (!sent) clearNative(w);
    w.knownMinimized = minimize && sent;
    if (minimize) {
        w.customRestoreUntil = 0;
    } else {
        w.restoringUntil = GetTickCount64() + 420;
        w.customRestoreUntil = quiet && sent ? w.restoringUntil : 0;
    }
    return sent;
}

unsigned long long nextGroup = 1;
HWND active = nullptr;
Window *lookup(HWND h) {
    for (auto &w : windows)
        if (w->h == h && w->valid()) return w.get();
    return nullptr;
}
int countGroup(const Window &w) {
    return (int)std::count_if(windows.begin(), windows.end(),
                              [&](auto &i) { return i->present && i->group == w.group; });
}
void bringFirst(Window &w) {
    auto it = std::find_if(windows.begin(), windows.end(), [&](auto &i) { return i.get() == &w; });
    if (it != windows.end()) std::rotate(windows.begin(), it, it + 1);
    active = w.h;
}
bool cloaked(HWND h) {
    DWORD value = 0;
    return SUCCEEDED(DwmGetWindowAttribute(h, DWMWA_CLOAKED, &value, sizeof value)) && value;
}
bool fullscreen(HWND h) {
    if (!h || IsIconic(h) || IsZoomed(h) || MonitorFromWindow(h, MONITOR_DEFAULTTONULL) != primary)
        return false;
    RECT r{};
    if (!GetWindowRect(h, &r) || r.left > screen.left || r.right < screen.right || r.top > screen.top ||
        r.bottom < screen.bottom)
        return false;
    wchar_t name[64]{};
    GetClassNameW(h, name, 64);
    return h != GetShellWindow() && wcscmp(name, L"WorkerW") != 0 && wcscmp(name, L"Progman") != 0;
}
bool allowed(HWND h, DWORD pid) {
    if (pid == ourPid || !pid || !IsWindowVisible(h) || GetWindow(h, GW_OWNER) || h == GetShellWindow())
        return false;
    auto ex = GetWindowLongPtr(h, GWL_EXSTYLE), style = GetWindowLongPtr(h, GWL_STYLE);
    if (ex & (WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST | WS_EX_TRANSPARENT)) return false;
    if ((style & WS_CHILD) || !(style & WS_MINIMIZEBOX)) return false;
    wchar_t name[128]{};
    GetClassNameW(h, name, (int)std::size(name));
    if (sandbox && wcscmp(name, L"SideStage.TestWindow") != 0) return false;
    for (auto s : {L"Progman", L"WorkerW", L"Shell_TrayWnd", L"Shell_SecondaryTrayWnd",
                   L"Windows.UI.Core.CoreWindow", L"ApplicationManager_DesktopShellWindow", L"#32770",
                   L"MultitaskingViewFrame", L"TaskManagerWindow"})
        if (!_wcsicmp(s, name)) return false;
    return MonitorFromWindow(h, MONITOR_DEFAULTTONULL) == primary && !cloaked(h) && !fullscreen(h);
}
// Explicit groups stay intact when per-application grouping is switched on or off.
void groupByApp(Window &w) {
    if (!view.together || w.manual || w.excluded || !w.valid()) return;
    if (w.appPath.empty()) {
        HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, w.pid);
        if (!process) return;
        wchar_t path[2048]{};
        DWORD size = (DWORD)std::size(path);
        if (QueryFullProcessImageNameW(process, 0, path, &size)) w.appPath.assign(path, size);
        CloseHandle(process);
    }
    if (w.appPath.empty()) return;
    const wchar_t *exe = wcsrchr(w.appPath.c_str(), L'\\');
    if (exe && (!_wcsicmp(exe + 1, L"ApplicationFrameHost.exe") || !_wcsicmp(exe + 1, L"rundll32.exe")))
        return;
    for (auto &i : windows)
        if (i.get() != &w && i->present && !i->manual && !i->excluded &&
            !_wcsicmp(i->appPath.c_str(), w.appPath.c_str())) {
            w.group = i->group;
            break;
        }
}
BOOL CALLBACK collect(HWND h, LPARAM) {
    DWORD pid = 0;
    auto tid = GetWindowThreadProcessId(h, &pid);
    if (!allowed(h, pid)) return TRUE;
    wchar_t title[512]{};
    if (!GetWindowTextW(h, title, (int)std::size(title))) return TRUE;
    auto w = lookup(h);
    if (!w) {
        windows.push_back(std::make_unique<Window>(h, pid, tid, nextGroup++));
        w = windows.back().get();
        groupByApp(*w);
    }
    w->present = true;
    if (IsIconic(h)) {
        w->knownMinimized = true;
        if (!w->quietSince || w->wantIconic) w->customRestoreUntil = 0;
    }
    if (w->title != title) w->title = title;
    return TRUE;
}
HICON windowIcon(Window &w) {
    if (!w.icon) {
        HICON src = (HICON)GetClassLongPtr(w.h, GCLP_HICON);
        DWORD_PTR icon = 0;
        if (SendMessageTimeoutW(w.h, WM_GETICON, ICON_BIG, dpi, SMTO_ABORTIFHUNG | SMTO_BLOCK, 20, &icon) &&
            icon)
            src = (HICON)icon;
        if (!src) src = (HICON)GetClassLongPtr(w.h, GCLP_HICONSM);
        if (!src) src = LoadIconW(nullptr, IDI_APPLICATION);
        w.icon = CopyIcon(src);
    }
    return w.icon;
}
void release(Window &w) {
    if (w.ours && w.valid() && IsWindowVisible(w.h)) {
        // Queue the inverse even if the target thread has not yet handled our minimize.
        ShowWindowAsync(w.h, SW_SHOWNOACTIVATE);
    }
    w.ours = false;
}
void releaseAll() {
    for (auto &w : windows)
        release(*w);
}
void restoreGroup(Window &current, bool explicitSwitch) {
    for (auto &w : windows) {
        if (w.get() != &current && w->present && w->group == current.group &&
            (w->ours || (explicitSwitch && IsIconic(w->h))) && w->valid()) {
            if (showManaged(*w, SW_SHOWNOACTIVATE)) w->ours = false;
        }
    }
}
void focusGroup(Window &current) {
    if (!view.enabled || !view.focus || !current.present || !current.valid() || IsIconic(current.h)) return;
    restoreGroup(current, false);
    for (auto &w : windows) {
        if (!w->present || w->excluded || w->group == current.group || w->ours || !w->valid() ||
            IsIconic(w->h) || !IsWindowEnabled(w->h) || w->h == GetForegroundWindow() ||
            !allowed(w->h, w->pid))
            continue;
        w->ours = showManaged(*w, SW_SHOWMINNOACTIVE);
    }
}
void selectWindow(HWND selected, bool join = false) {
    auto w = lookup(selected);
    if (!w || !w->present || !allowed(w->h, w->pid)) return;
    if (join) {
        if (auto a = lookup(active); a && a->present) {
            auto old = w->group;
            for (auto &i : windows)
                if (i->group == old || i->group == a->group) {
                    i->manual = true;
                    i->excluded = false;
                    i->group = a->group;
                }
        }
    }
    restoreGroup(*w, true);
    if (IsIconic(w->h) || w->ours) {
        if (!showManaged(*w, SW_RESTORE)) return;
        w->ours = false;
    }
    // Windows decides whether the user's last input permits activation.
    HWND target = GetLastActivePopup(w->h);
    if (!target || !IsWindowVisible(target)) target = w->h;
    SetForegroundWindow(target);
    // The foreground hook commits the switch. One trailing pass reconciles delayed
    // restores, popups and apps that decline activation, even during an input burst.
    queued = SetTimer(panel, Sync, 105, nullptr) != 0;
}
void splitGroup(HWND h) {
    if (auto w = lookup(h)) {
        auto g = w->group;
        for (auto &i : windows)
            if (i->group == g) {
                i->group = nextGroup++;
                i->manual = true;
            }
        if (auto a = lookup(active)) focusGroup(*a);
        requestSync();
    }
}

motion::Clock frameClock;
motion::Transition transition;
motion::Track rail;
bool moving() { return view.systemMotion && view.motion != 2; }
double duration(double ms) { return moving() ? ms * (view.motion == 1 ? .63 : 1.) : 0.; }
void frame() { frameClock.request(panel); }
struct Tile {
    HWND h = nullptr, source = nullptr;
    HWND partner = nullptr, third = nullptr;
    bool labels = false;
    RECT backPreview{};
    HTHUMBNAIL thumb = nullptr, backThumb = nullptr;
    void outline(bool expanded);
    std::wstring caption;
    int members = 0, width = 0, height = 0;
    bool hover = false;
    POINT placed{INT_MIN, INT_MIN};
    motion::Track y, lift;
    RECT preview{};
    void reset() {
        if (thumb) DwmUnregisterThumbnail(thumb);
        if (backThumb) DwmUnregisterThumbnail(backThumb);
        backThumb = nullptr;
        backPreview = {};
        partner = nullptr;
        third = nullptr;
        thumb = nullptr;
        source = nullptr;
        hover = false;
        preview = {};
        lift.jump(0);
    }
    void clear() {
        reset();
        placed = {INT_MIN, INT_MIN};
        if (h) ShowWindow(h, SW_HIDE);
    }
    void bind(Window &w, int newY, double time);
};
std::array<Tile, maxTiles> tiles;
struct Drag {
    HWND tile = nullptr, source = nullptr;
    int start = 0, distance = 0;
} drag;
constexpr int dragThreshold = 48;
std::vector<HWND> groups;
int first = 0, capacity = 0;
ULONGLONG lastInside = 0;
bool edgeTimer = false;
int tileX(float visible) {
    int offset = (int)std::lround(px(cardWidth + 10) * visible);
    return view.right ? work.right - offset : work.left - px(cardWidth) + offset;
}
POINT tilePoint(const Tile &t) {
    int offset = drag.tile == t.h ? drag.distance : (int)std::lround(t.lift.value) * (view.right ? -1 : 1);
    return {tileX(rail.value) + offset, (int)std::lround(t.y.value)};
}
constexpr UINT moveFlags = SWP_NOACTIVATE | SWP_NOSENDCHANGING | SWP_NOOWNERZORDER;
void place(Tile &t) {
    t.placed = tilePoint(t);
    SetWindowPos(t.h, HWND_TOPMOST, t.placed.x, t.placed.y, t.width, t.height, moveFlags | SWP_SHOWWINDOW);
}
RECT previewRect(int width, int height, int layer = 0) {
    if (width <= 0 || height <= 0) return {};
    const int maxW = px(layer ? 105 : 150), maxH = px(layer ? 65 : 80);
    double k = std::min((double)maxW / width, (double)maxH / height);
    int w = std::max(1, (int)std::round(width * k)), h = std::max(1, (int)std::round(height * k));
    int cx = px(layer == 1 ? 99 : layer == 2 ? 59 : 79);
    int cy = px(layer == 1 ? 49 : layer == 2 ? 35 : 42);
    return {cx - w / 2, cy - h / 2, cx + (w + 1) / 2, cy + (h + 1) / 2};
}
// Clip the host itself. The empty area between previews remains part of the desktop.
void Tile::outline(bool expanded) {
    HRGN shape = CreateRectRgn(0, 0, 0, 0);
    auto add = [&](RECT r, int radius) {
        if (IsRectEmpty(&r)) return;
        auto part =
            CreateRoundRectRgn(r.left, r.top, r.right + 1, r.bottom + 1, px(radius * 2), px(radius * 2));
        if (part) {
            CombineRgn(shape, shape, part, RGN_OR);
            DeleteObject(part);
        }
    };
    auto addPreview = [&](RECT r) {
        if (!IsRectEmpty(&r)) {
            InflateRect(&r, px(1), px(1));
            add(r, 7);
        }
    };
    if (thumb)
        addPreview(preview);
    else
        add({px(50), px(15), px(108), px(73)}, 13);
    if (backThumb) addPreview(backPreview);
    int strip = expanded ? 154 : 10 + 26 * std::clamp(members, 1, 3) + (members > 3 ? 26 : 0);
    add({px((cardWidth - strip) / 2), px(82), px((cardWidth + strip) / 2), px(112)}, 11);
    if (!SetWindowRgn(h, shape, TRUE)) DeleteObject(shape);
}
bool updatePreview(HWND h, HWND src, HTHUMBNAIL &link, RECT &bounds, int layer) {
    if (!src) return false;
    if (!link && FAILED(DwmRegisterThumbnail(h, src, &link))) return false;
    SIZE size{};
    if (SUCCEEDED(DwmQueryThumbnailSourceSize(link, &size))) {
        RECT dest = previewRect(size.cx, size.cy, layer);
        if (!IsRectEmpty(&dest)) {
            if (EqualRect(&bounds, &dest)) return false;
            DWM_THUMBNAIL_PROPERTIES p{};
            p.dwFlags = DWM_TNP_RECTDESTINATION | DWM_TNP_VISIBLE | DWM_TNP_OPACITY;
            p.rcDestination = dest;
            p.fVisible = TRUE;
            p.opacity = layer == 2 ? 218 : 255;
            if (SUCCEEDED(DwmUpdateThumbnailProperties(link, &p))) {
                bounds = dest;
                return true;
            }
        }
    }
    DwmUnregisterThumbnail(link);
    link = nullptr;
    bool changed = !IsRectEmpty(&bounds);
    bounds = {};
    return changed;
}
void Tile::bind(Window &w, int newY, double time) {
    int newW = px(cardWidth), newH = px(cardHeight);
    std::array<HWND, 3> peers{w.h};
    int n = 1;
    for (auto &other : windows) {
        if (!other->present || other->group != w.group || other.get() == &w) continue;
        if (n < 3) peers[n] = other->h;
        n++;
    }
    bool different = peers[0] != source || peers[1] != partner, resize = newW != width || newH != height;
    if (different) {
        reset();
        source = w.h;
        partner = peers[1];
    }
    bool repaint = different || resize || members != n || caption != w.title || third != peers[2] ||
                   labels != view.labels;
    members = n;
    third = peers[2];
    labels = view.labels;
    if (caption != w.title) {
        caption = w.title;
        SetWindowTextW(h, caption.c_str());
    }
    width = newW;
    height = newH;
    for (auto peer : peers)
        if (peer)
            if (auto item = lookup(peer)) windowIcon(*item);
    if (different && rail.value > .95f && moving() && (transition.running() || view.focus)) {
        lift.jump((float)-px(25));
        lift.move(0, time, duration(190));
        frame();
    }
    if (different || resize)
        y.jump((float)newY);
    else
        y.move((float)newY, time, duration(195));
    if (y.span) frame();
    // DWM stacks in registration order, rear first.
    repaint |= updatePreview(h, partner, backThumb, backPreview, 2);
    repaint |= updatePreview(h, source, thumb, preview, backThumb ? 1 : 0);
    if (repaint) outline(hover || labels);
    auto pos = tilePoint(*this);
    if (resize || different || (!y.span && pos.y != placed.y) || !IsWindowVisible(h)) place(*this);
    if (repaint) invalidate(h);
}
void layout() {
    int count = std::min(capacity, (int)groups.size() - first);
    if (rail.value == 0 && rail.goal == 0) count = 0;
    int y = (work.top + work.bottom - count * px(cardHeight + 10) + px(10)) / 2;
    std::array<Tile *, maxTiles> slots{};
    std::array<bool, maxTiles> used{};
    // Keep the HWND and live DWM link of every surviving card, even when its MRU rank changes.
    for (int i = 0; i < count; i++) {
        for (int j = 0; j < maxTiles; j++)
            if (tiles[j].source == groups[first + i]) {
                slots[i] = &tiles[j];
                used[j] = true;
                break;
            }
    }
    auto time = motion::now();
    for (int i = 0; i < count; i++) {
        if (!slots[i])
            for (int j = 0; j < maxTiles; j++)
                if (!used[j]) {
                    slots[i] = &tiles[j];
                    used[j] = true;
                    break;
                }
        if (auto w = lookup(groups[first + i]))
            slots[i]->bind(*w, y + i * px(cardHeight + 10), time);
        else
            slots[i]->clear();
    }
    for (int i = 0; i < maxTiles; i++)
        if (!used[i] && tiles[i].source) tiles[i].clear();
}
void showBar(bool visible, bool immediately = false) {
    float target = visible ? 1.f : 0.f;
    if (target == rail.goal && !immediately) return;
    if (immediately || !moving()) {
        rail.jump(target);
        layout();
        for (auto &t : tiles)
            if (t.source) place(t);
        return;
    }
    rail.move(target, motion::now(), duration(visible ? 180 : 155));
    if (visible || !rail.span) layout();
    if (rail.span) frame();
}
void hoverTile(Tile &t, bool on, bool allowLift = true) {
    if (t.hover == on) return;
    t.hover = on;
    if (t.source) t.outline(on || t.labels);
    t.lift.move(on && allowLift && moving() ? (float)px(6) : 0.f, motion::now(), duration(115));
    if (t.lift.span) frame();
    invalidate(t.h);
}
// Bounded frame timestamps for the isolated desktop harness only.
std::array<double, 128> frameTimes{};
size_t traceSize = 0;
void advance() {
    frameClock.received();
    double time = motion::now();
    if (sandbox && transition.running() && traceSize < frameTimes.size()) frameTimes[traceSize++] = time;
    bool more = transition.step(time);
    bool sliding = rail.span > 0;
    more |= rail.step(time);
    HDWP batch = nullptr;
    bool failed = false;
    for (auto &t : tiles)
        if (t.source) {
            more |= t.y.step(time);
            more |= t.lift.step(time);
            auto pos = tilePoint(t);
            if (t.placed.x == pos.x && t.placed.y == pos.y) continue;
            t.placed = pos;
            if (!batch) batch = BeginDeferWindowPos(maxTiles);
            if (batch)
                batch = DeferWindowPos(batch, t.h, nullptr, pos.x, pos.y, 0, 0,
                                       SWP_NOACTIVATE | SWP_NOSIZE | SWP_NOZORDER);
            if (!batch) {
                failed = true;
                break;
            }
        }
    if (batch && !EndDeferWindowPos(batch)) failed = true;
    if (failed)
        for (auto &t : tiles)
            if (t.source) place(t);
    if (sliding && !rail.span && rail.goal == 0) layout();
    if (more) frame();
}
void stopMotion() {
    transition.cancel();
    rail.jump(rail.goal);
    for (auto &t : tiles)
        if (t.source) {
            t.y.jump(t.y.goal);
            t.lift.jump(0);
            place(t);
        }
    if (!rail.goal) layout();
}
void stageChange(Window *old, Window &current) {
    if (!moving() || !view.enabled || capacity < 1 || !old || !old->present || !old->valid() ||
        old->group == current.group || old->excluded || IsIconic(old->h) || fullscreen(current.h) ||
        GetForegroundWindow() != current.h) {
        transition.cancel();
        return;
    }
    RECT previous{}, next{};
    if (!GetWindowRect(old->h, &previous) || !GetWindowRect(current.h, &next)) return;
    RECT slot = previewRect(next.right - next.left, next.bottom - next.top);
    RECT landing = previewRect(previous.right - previous.left, previous.bottom - previous.top);
    if (IsRectEmpty(&slot) || IsRectEmpty(&landing)) return;
    int n = std::clamp((int)groups.size(), 1, capacity);
    int top = (work.top + work.bottom - n * px(cardHeight + 10) + px(10)) / 2;
    int x = tileX(1);
    OffsetRect(&landing, x, top);
    OffsetRect(&slot, x, top);
    for (auto &t : tiles)
        if ((t.source == current.h || t.partner == current.h) && !IsRectEmpty(&t.preview)) {
            slot = t.partner == current.h && !IsRectEmpty(&t.backPreview) ? t.backPreview : t.preview;
            OffsetRect(&slot, t.placed.x, t.placed.y);
            break;
        }
    // Decide independently for each direction, including taskbar restores
    // that Windows has already started and which we cannot suppress retroactively.
    auto now = GetTickCount64();
    bool restoring = current.knownMinimized || current.ours || current.restoringUntil > now;
    bool incoming = !view.nativeMotion || !restoring || current.customRestoreUntil > now;
    bool outgoing = view.focus && !old->ours && IsWindowEnabled(old->h) && allowed(old->h, old->pid) &&
                    prepareNative(*old, true);
    if (sandbox) {
        if (!incoming) stats.external++;
        if (view.focus && !outgoing) stats.fallback++;
    }
    if (!outgoing && !incoming) {
        transition.cancel();
        return;
    }
    transition.start(outgoing ? old->h : nullptr, incoming ? current.h : nullptr, previous, next, slot,
                     landing, work, px(26), duration(view.focus ? 235 : 185));
    if (transition.running()) {
        if (sandbox) traceSize = 0;
        frame();
    }
}
void edgeCheck() {
    POINT p{};
    if (!GetCursorPos(&p)) return;
    int dist = view.right ? work.right - 1 - p.x : p.x - work.left;
    bool here = p.y >= work.top && p.y < work.bottom && dist >= 0;
    auto now = GetTickCount64();
    if ((here && dist <= (rail.goal ? px(cardWidth + 26) : px(3))) || menuActive) lastInside = now;
    showBar(lastInside != 0 && now - lastInside < 380);
}
void visibility() {
    HWND fg = GetForegroundWindow();
    bool suppressed = !view.enabled || groups.empty() || fullscreen(fg);
    if (suppressed) {
        if (!view.enabled || fullscreen(fg)) transition.cancel();
        KillTimer(panel, Edge);
        edgeTimer = false;
        lastInside = 0;
        showBar(false, true);
        return;
    }
    bool cover = false;
    bool previewing = IsWindowVisible(panel) && !IsIconic(panel) && fg == panel;
    RECT strip = work;
    if (view.right)
        strip.left = strip.right - px(cardWidth + 18);
    else
        strip.right = strip.left + px(cardWidth + 18);
    int half = std::min(capacity, (int)groups.size()) * px(cardHeight + 10) / 2;
    strip.top = (work.top + work.bottom) / 2 - half;
    strip.bottom = strip.top + 2 * half;
    // A free edge remains usable, even when smart hiding is on.
    for (auto &w : windows) {
        if (!view.smart || previewing) break;
        RECT bounds{}, overlap{};
        if (w->present && !IsIconic(w->h) && GetWindowRect(w->h, &bounds) &&
            IntersectRect(&overlap, &strip, &bounds)) {
            cover = true;
            break;
        }
    }
    if (view.edgeOnly && !previewing) cover = true;
    if (cover) {
        if (!edgeTimer) {
            edgeTimer = true;
            SetTimer(panel, Edge, 80, nullptr);
        }
        edgeCheck();
    } else {
        if (edgeTimer) {
            KillTimer(panel, Edge);
            edgeTimer = false;
            lastInside = 0;
        }
        showBar(true);
    }
    if (rail.goal > 0) layout();
}
void rebuild() {
    auto a = lookup(active);
    groups.clear();
    static std::vector<unsigned long long> seen;
    seen.clear();
    seen.reserve(windows.size());
    for (auto &w : windows)
        if (w->present) {
            if (a && w->group == a->group) continue;
            if (std::find(seen.begin(), seen.end(), w->group) != seen.end()) continue;
            seen.push_back(w->group);
            groups.push_back(w->h);
        }
    capacity = std::clamp((int)(work.bottom - work.top) / px(cardHeight + 10), 1, maxTiles);
    first = std::clamp(first, 0, std::max(0, (int)groups.size() - capacity));
    int n = (int)std::count_if(windows.begin(), windows.end(), [](auto &w) { return w->present; });
    int members = a ? countGroup(*a) : 0;
    if (view.count != n || view.group != members) {
        view.count = n;
        view.group = members;
        invalidate(panel);
    }
    visibility();
}
void commit(Window *previous, Window &next, bool enforce) {
    bool changed = active != next.h;
    if (changed) {
        stageChange(previous, next);
        bringFirst(next);
        first = 0;
    }
    next.knownMinimized = false;
    next.ours = false;
    if (changed || enforce) focusGroup(next);
}

void sync(bool enforce = false) {
    if (closing || menuActive || drag.tile) return;
    if (!view.enabled && !IsWindowVisible(panel)) {
        active = nullptr;
        transition.cancel();
        KillTimer(panel, Edge);
        edgeTimer = false;
        lastInside = 0;
        showBar(false, true);
        groups.clear();
        return;
    }
    for (auto &w : windows)
        w->present = false;
    EnumWindows(collect, 0);
    std::erase_if(windows, [](auto &w) {
        if (w->present) return false;
        if (w->ours && w->valid() && IsWindowVisible(w->h)) {
            if (cloaked(w->h)) return false;
            release(*w);
        }
        return true;
    });
    auto fg = GetForegroundWindow();
    watchForeground(fg);
    auto a = lookup(active);
    auto w = lookup(fg);
    if (!w && fg) w = lookup(GetAncestor(fg, GA_ROOTOWNER));
    if (!a || !a->present || a->excluded || IsIconic(a->h)) active = nullptr;
    if (w && w->present && !w->excluded && !IsIconic(w->h)) {
        commit(a, *w, enforce);
    } else if (!fullscreen(fg)) {
        if (!active)
            for (auto &i : windows)
                if (i->present && !i->excluded && !IsIconic(i->h)) {
                    active = i->h;
                    break;
                }
        if (enforce)
            if (auto i = lookup(active)) focusGroup(*i);
    }
    rebuild();
}

void foreground() {
    if (closing || menuActive || drag.tile) return;
    HWND fg = GetForegroundWindow();
    Window *next = lookup(fg);
    // Do not enumerate the whole desktop on an MRU hit. Revalidate the target,
    // then reconcile the rest when bursts of shell and geometry events settle.
    if (next && view.enabled && next->present && !next->excluded && !IsIconic(fg) && allowed(fg, next->pid)) {
        watchForeground(fg);
        if (fg != active) {
            commit(lookup(active), *next, false);
            rebuild();
        }
        queued = SetTimer(panel, Sync, 105, nullptr) != 0;
        return;
    }
    sync();
}

#ifndef PANEPLUME_STORE
std::wstring runCommand() {
    wchar_t file[32768]{};
    GetModuleFileNameW(nullptr, file, (DWORD)std::size(file));
    return L"\"" + std::wstring(file) + L"\" --tray";
}
#endif
void loadPrefs() {
    ui::use(ui::Language::System);
    if (sandbox) {
        view.smart = false;
        return;
    }
    DWORD value = 0, bytes = sizeof value;
    if (RegGetValueW(HKEY_CURRENT_USER, prefs, L"Options", RRF_RT_REG_DWORD, nullptr, &value, &bytes) ==
        ERROR_SUCCESS) {
        view.enabled = (value & 1) != 0;
        view.focus = (value & 2) != 0;
        view.smart = (value & 4) != 0;
        view.right = (value & 8) != 0;
        view.preferStage = (value & 64) != 0;
        view.together = (value & 128) != 0;
        view.edgeOnly = (value & 256) != 0;
        view.labels = (value & 512) != 0;
        const auto language = ui::decode((value >> 10) & 3);
        if (language != ui::Language::System) ui::use(language);
        view.motion = std::min(2, (int)((value >> 4) & 3));
    }
#ifndef PANEPLUME_STORE
    wchar_t command[32768]{};
    bytes = sizeof command;
    if (RegGetValueW(HKEY_CURRENT_USER, runPath, L"PanePlume", RRF_RT_REG_SZ, nullptr, command, &bytes) ==
        ERROR_SUCCESS)
        view.startup = runCommand() == command;
#endif
}
void savePrefs() {
    if (sandbox) return;
    DWORD value = (view.enabled ? 1 : 0) | (view.focus ? 2 : 0) | (view.smart ? 4 : 0) |
                  (view.right ? 8 : 0) | (view.motion << 4) | (view.preferStage ? 64 : 0) |
                  (view.together ? 128 : 0) | (view.edgeOnly ? 256 : 0) | (view.labels ? 512 : 0) |
                  (static_cast<DWORD>(ui::preference) << 10);
    RegSetKeyValueW(HKEY_CURRENT_USER, prefs, L"Options", REG_DWORD, &value, sizeof value);
}
void setStartup() {
    if (sandbox) return;
#ifdef PANEPLUME_STORE
    ShellExecuteW(panel, L"open", L"ms-settings:startupapps", nullptr, nullptr, SW_SHOWNORMAL);
#else
    auto command = runCommand();
    auto status = view.startup
                      ? RegDeleteKeyValueW(HKEY_CURRENT_USER, runPath, L"PanePlume")
                      : RegSetKeyValueW(HKEY_CURRENT_USER, runPath, L"PanePlume", REG_SZ, command.c_str(),
                                        (DWORD)(command.size() + 1) * sizeof(wchar_t));
    if (status == ERROR_SUCCESS)
        view.startup = !view.startup;
    else
        MessageBoxW(
            panel,
            pick(L"无法修改当前用户的登录启动项。", L"Could not change startup for this Windows account."),
            ui::name(), MB_OK | MB_ICONWARNING);
#endif
}
void hotkey();
void showPanel() {
    if (!view.hotkey) {
        hotkey();
        invalidate(panel);
    }
    ShowWindow(panel, IsIconic(panel) ? SW_RESTORE : SW_SHOW);
    SetForegroundWindow(panel);
}
void tray(DWORD action) {
    if (sandbox) return;
    NOTIFYICONDATAW n{};
    n.cbSize = sizeof n;
    n.hWnd = panel;
    n.uID = 1;
    n.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    n.hIcon = view.logo;
    n.uCallbackMessage = trayEvent;
    wcscpy_s(n.szTip, ui::name());
    wcscat_s(n.szTip, L" · ");
    wcscat_s(n.szTip, ui::mode(view.enabled, view.focus));
    trayOk = Shell_NotifyIconW(action, &n) != FALSE;
}
void hotkey() {
    if (sandbox || view.hotkey) return;
    SetLastError(ERROR_SUCCESS);
    view.hotkey = RegisterHotKey(panel, 1, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, VK_SPACE) != FALSE;
    if (view.hotkey)
        view.hotkeyError = 0;
    else {
        view.hotkeyError = GetLastError();
        if (!view.hotkeyError) view.hotkeyError = ERROR_GEN_FAILURE;
    }
}
void groupApplications(bool together) {
    view.together = together;
    for (auto &w : windows)
        if (!w->manual) w->group = nextGroup++;
    if (together)
        for (auto &w : windows)
            if (w->present) groupByApp(*w);
}
UINT panelDpi(HWND h) {
    RECT r{};
    GetClientRect(h, &r);
    return r.right > 0 ? MulDiv(r.right, 96, panelWidth) : GetDpiForWindow(h);
}
UINT fitDpi(UINT desired, RECT area) {
    return std::max(1, std::min({(int)desired, (int)(area.right - area.left) * 96 / panelWidth,
                                 (int)(area.bottom - area.top) * 96 / panelHeight}));
}
void setLanguage(ui::Language choice) {
    ui::use(choice);
    SetWindowTextW(panel, ui::name());
    tray(NIM_MODIFY);
    invalidate(panel);
    for (auto &t : tiles)
        if (t.h && t.source) invalidate(t.h);
}
void languageMenu() {
    if (menuActive) return;
    auto menu = CreatePopupMenu();
    if (!menu) return;
    menuActive = true;
    AppendMenuW(menu, MF_STRING, 1, pick(L"跟随系统", L"Use system language"));
    AppendMenuW(menu, MF_STRING, 2, L"English");
    AppendMenuW(menu, MF_STRING, 3, L"简体中文");
    CheckMenuRadioItem(menu, 1, 3, 1 + static_cast<UINT>(ui::preference), MF_BYCOMMAND);
    auto rect = buttons[LanguageMenu];
    POINT p{scaled(rect.x + rect.w, panelDpi(panel)), scaled(rect.y + rect.h, panelDpi(panel))};
    ClientToScreen(panel, &p);
    UINT chosen =
        TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTALIGN | TPM_RIGHTBUTTON, p.x, p.y, 0, panel, nullptr);
    DestroyMenu(menu);
    menuActive = false;
    if (chosen && chosen <= 3) {
        setLanguage(ui::decode(chosen - 1));
        savePrefs();
    }
    requestSync();
}
void options() {
    if (menuActive) return;
    menuActive = true;
    HMENU m = CreatePopupMenu();
    auto option = [&](UINT id, const wchar_t *title, bool checked = false) {
        AppendMenuW(m, MF_STRING | (checked ? MF_CHECKED : 0), id, title);
    };
    option(1, pick(L"同一应用的窗口一起显示", L"Group windows by app"), view.together);
    option(2, pick(L"仅在鼠标靠边时显示侧栏", L"Show the strip only at the screen edge"), view.edgeOnly);
    option(3, pick(L"始终显示窗口标题", L"Always show window titles"), view.labels);
    if (view.group > 1) {
        AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
        option(4, pick(L"从当前组移出前台窗口", L"Remove the active window from the group"));
    }
    POINT p{scaled(172, panelDpi(panel)), scaled(648, panelDpi(panel))};
    ClientToScreen(panel, &p);
    int chosen =
        TrackPopupMenu(m, TPM_RETURNCMD | TPM_BOTTOMALIGN | TPM_RIGHTBUTTON, p.x, p.y, 0, panel, nullptr);
    DestroyMenu(m);
    menuActive = false;
    if (chosen == 1) {
        groupApplications(!view.together);
    } else if (chosen == 2)
        view.edgeOnly = !view.edgeOnly;
    else if (chosen == 3)
        view.labels = !view.labels;
    else if (chosen == 4) {
        if (auto w = lookup(active)) {
            w->manual = true;
            w->group = nextGroup++;
        }
    }
    if (chosen) {
        savePrefs();
        sync(chosen == 1 || chosen == 4);
        invalidate(panel);
    } else
        requestSync();
}
void action(Button b) {
    bool enforce = false;
    switch (b) {
    case LanguageMenu:
        languageMenu();
        return;
    case Minimize:
        ShowWindow(panel, SW_MINIMIZE);
        return;
    case Close:
        if (trayOk || sandbox)
            ShowWindow(panel, SW_HIDE);
        else
            DestroyWindow(panel);
        return;
    case Quit:
        DestroyWindow(panel);
        return;
    case Enabled:
        view.enabled = !view.enabled;
        enforce = view.enabled;
        break;
    case Focus:
        view.focus = !view.focus;
        enforce = view.focus;
        break;
    case Smart:
        view.edgeOnly = false;
        view.smart = !view.smart;
        break;
    case Left:
    case Right:
        stopMotion();
        view.right = b == Right;
        for (auto &t : tiles)
            if (t.source) place(t);
        break;
    case Split:
        splitGroup(active);
        break;
    case Natural:
    case Quick:
    case Still:
        view.motion = b - Natural;
        stopMotion();
        break;
    case PreferStage:
        view.preferStage = !view.preferStage;
        stopMotion();
        break;
    case Options:
        options();
        return;
    case Startup:
        setStartup();
        break;
    default:
        return;
    }
    if (!view.enabled || !view.preferStage || !moving() || b == Focus) sweepNative(true);
    if (b == Focus || !view.enabled) transition.cancel();
    if (!view.enabled || !view.focus) releaseAll();
    savePrefs();
    sync(enforce);
    tray(NIM_MODIFY);
    invalidate(panel);
    SetTimer(panel, Recheck, 220, nullptr);
}
void cycle() {
    if (!view.enabled) {
        showPanel();
        return;
    }
    if (!groups.empty())
        selectWindow(groups.front());
    else if (auto w = lookup(active); w && countGroup(*w) > 1) {
        for (auto &i : windows)
            if (i->present && i->group == w->group && i->h != active) {
                selectWindow(i->h);
                break;
            }
    }
}
void context(HWND target) {
    if (menuActive) return;
    menuActive = true;
    HMENU menu = CreatePopupMenu();
    auto add = [&](UINT id, const wchar_t *title, UINT flags = 0) {
        AppendMenuW(menu, MF_STRING | flags, id, title);
    };
    auto sep = [&]() { AppendMenuW(menu, MF_SEPARATOR, 0, nullptr); };
    std::vector<HWND> entries;
    if (auto w = lookup(target)) {
        for (auto &i : windows)
            if (i->present && i->group == w->group) {
                entries.push_back(i->h);
                auto title = i->title.substr(0, 58);
                std::replace(title.begin(), title.end(), L'&', L'＆');
                add(100 + (UINT)entries.size(), title.c_str());
            }
        sep();
        if (active) add(50, pick(L"加入当前组\tShift + 单击", L"Add to current group\tShift + click"));
        if (entries.size() > 1)
            add(51, pick(L"解散这一组", L"Ungroup these windows"));
        else
            add(53, pick(L"专注时保持此窗口展开", L"Keep visible in focus mode"),
                w->excluded ? MF_CHECKED : 0);
        sep();
    }
    if (view.group > 1) add(Split, pick(L"解散当前组", L"Ungroup current windows"));
    add(52, pick(L"打开窗翎设置", L"Open PanePlume settings"));
    add(Enabled,
        view.enabled ? pick(L"暂停调度", L"Pause switching") : pick(L"启用调度", L"Resume switching"));
    add(Focus, ui::focus(), view.focus ? MF_CHECKED : 0);
    add(Smart, ui::smartHide(), view.smart ? MF_CHECKED : 0);
    sep();
    add(Quit, ui::quit());
    POINT p{};
    GetCursorPos(&p);
    SetForegroundWindow(panel);
    auto id = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, 0, panel, nullptr);
    DestroyMenu(menu);
    PostMessageW(panel, WM_NULL, 0, 0);
    menuActive = false;
    if (id >= 101 && (size_t)(id - 101) < entries.size())
        selectWindow(entries[id - 101]);
    else if (id == 50)
        selectWindow(target, true);
    else if (id == 51)
        splitGroup(target);
    else if (id == 52)
        showPanel();
    else if (id == 53) {
        if (auto w = lookup(target)) {
            w->excluded = !w->excluded;
            if (w->excluded)
                release(*w);
            else if (auto a = lookup(active))
                focusGroup(*a);
        }
    } else if (id)
        action((Button)id);
    requestSync();
}
void watchLeave(HWND h) {
    TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, h, 0};
    TrackMouseEvent(&t);
}
LRESULT CALLBACK cardProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    auto t = (Tile *)GetWindowLongPtrW(h, GWLP_USERDATA);
    if (m == WM_NCCREATE) {
        t = (Tile *)((CREATESTRUCTW *)lp)->lpCreateParams;
        SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)t);
    }
    if (!t) return DefWindowProcW(h, m, wp, lp);
    switch (m) {
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        auto w = lookup(t->source);
        bool joining = drag.tile == h && std::abs(drag.distance) >= px(dragThreshold);
        auto second = lookup(t->partner), third = lookup(t->third);
        paintCard(h, {w ? w->icon : nullptr, second ? second->icon : nullptr, third ? third->icon : nullptr},
                  joining ? pick(L"松开加入当前组", L"Drop to group") : t->caption, t->members,
                  t->hover || t->labels || joining, t->thumb != nullptr);
        return 0;
    }
    case WM_LBUTTONDOWN: {
        RECT r{};
        GetWindowRect(h, &r);
        POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        HWND selected = t->source;
        if (t->partner && PtInRect(&t->backPreview, p) && !PtInRect(&t->preview, p)) selected = t->partner;
        if (!t->hover && !t->labels && p.y >= px(82)) {
            int strip = 10 + 26 * std::clamp(t->members, 1, 3) + (t->members > 3 ? 26 : 0);
            int index = (p.x - px((cardWidth - strip) / 2 + 5)) / px(26);
            if (index == 1 && t->partner) selected = t->partner;
            if (index == 2 && t->third) selected = t->third;
        }
        drag = {h, selected, r.left + GET_X_LPARAM(lp), 0};
        SetCapture(h);
        return 0;
    }
    case WM_CANCELMODE:
        if (drag.tile == h) ReleaseCapture();
        return 0;
    case WM_CAPTURECHANGED:
        if (drag.tile == h) {
            drag = {};
            if (t->source) {
                t->outline(t->hover || t->labels);
                place(*t);
            }
            invalidate(h);
            requestSync();
        }
        return 0;
    case WM_MOUSEMOVE:
        if (drag.tile == h && active) {
            RECT r{};
            GetWindowRect(h, &r);
            int dx = r.left + GET_X_LPARAM(lp) - drag.start;
            int sign = view.right ? -1 : 1;
            int offset = std::clamp(sign * dx, 0, px(100));
            bool repaint = (offset >= px(dragThreshold)) != (std::abs(drag.distance) >= px(dragThreshold));
            drag.distance = sign * offset;
            place(*t);
            if (repaint) {
                t->outline(t->hover || t->labels || offset >= px(dragThreshold));
                invalidate(h);
            }
        }
        if (!t->hover && GET_Y_LPARAM(lp) < px(82)) {
            int x = GET_X_LPARAM(lp);
            hoverTile(*t, true, (view.right ? t->width - x : x) > px(7));
            watchLeave(h);
        }
        return 0;
    case WM_MOUSELEAVE:
        hoverTile(*t, false);
        return 0;
    case WM_LBUTTONUP: {
        if (drag.tile != h) return 0;
        bool join = (wp & MK_SHIFT) != 0 || std::abs(drag.distance) >= px(dragThreshold);
        HWND source = drag.source;
        ReleaseCapture();
        selectWindow(source, join);
        return 0;
    }
    case WM_RBUTTONUP:
        context(t->source);
        return 0;
    case WM_MOUSEWHEEL: {
        int next = std::clamp(first + (GET_WHEEL_DELTA_WPARAM(wp) > 0 ? -1 : 1), 0,
                              std::max(0, (int)groups.size() - capacity));
        if (first != next) {
            first = next;
            layout();
        }
        return 0;
    }
    }
    return DefWindowProcW(h, m, wp, lp);
}
Button hit(HWND h, LPARAM lp) {
    auto d = panelDpi(h);
    int x = MulDiv(GET_X_LPARAM(lp), 96, d), y = MulDiv(GET_Y_LPARAM(lp), 96, d);
    for (int i = 1; i < End; i++) {
        auto a = buttons[i];
        if (x >= a.x && y >= a.y && x < a.x + a.w && y < a.y + a.h) return (Button)i;
    }
    return None;
}
void metrics() {
    primary = MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{};
    mi.cbSize = sizeof mi;
    GetMonitorInfoW(primary, &mi);
    work = mi.rcWork;
    screen = mi.rcMonitor;
    dpi = GetDpiForSystem();
    BOOL on = TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &on, 0);
    view.systemMotion = on != FALSE && !GetSystemMetrics(SM_REMOTESESSION);
    ANIMATIONINFO info{sizeof(ANIMATIONINFO), TRUE};
    view.nativeMotion =
        !SystemParametersInfoW(SPI_GETANIMATION, sizeof info, &info, 0) || info.iMinAnimate != FALSE;
}
void updateDesktop() {
    sweepNative(true);
    stopMotion();
    metrics();
    if (panel) invalidate(panel);
    showBar(false, true);
    requestSync();
}
void shutdown() {
    closing = true;
    sweepNative(true);
    frameClock.close();
    transition.close();
    if (geometryHook) UnhookWinEvent(geometryHook);
    for (auto h : hooks)
        UnhookWinEvent(h);
    hooks.clear();
    if (view.hotkey) UnregisterHotKey(panel, 1);
    tray(NIM_DELETE);
    for (auto &t : tiles) {
        t.clear();
        if (t.h) DestroyWindow(t.h);
    }
    releaseAll();
    windows.clear();
    PostQuitMessage(0);
}
LRESULT CALLBACK panelProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    if (taskbarCreated && m == taskbarCreated) {
        tray(NIM_ADD);
        return 0;
    }
    switch (m) {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
        paintPanel(h, view);
        return 0;
    case WM_DPICHANGED: {
        RECT r = *(RECT *)lp;
        MONITORINFO info{};
        info.cbSize = sizeof info;
        if (!GetMonitorInfoW(MonitorFromRect(&r, MONITOR_DEFAULTTONEAREST), &info)) info.rcWork = work;
        auto area = info.rcWork;
        auto scale = fitDpi(HIWORD(wp), area);
        int width = scaled(panelWidth, scale), height = scaled(panelHeight, scale);
        SetWindowPos(h, nullptr, std::clamp(r.left, area.left, area.right - width),
                     std::clamp(r.top, area.top, area.bottom - height), width, height,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        invalidate(h);
        return 0;
    }
    case WM_ACTIVATE:
    case WM_SHOWWINDOW:
        if (panel) requestSync();
        break;
    case WM_SETTINGCHANGE:
        if (panel && ui::preference == ui::Language::System && ui::chinese != ui::systemChinese())
            setLanguage(ui::Language::System);
        [[fallthrough]];
    case WM_DISPLAYCHANGE:
        if (panel) updateDesktop();
        return 0;
    case WM_LBUTTONDOWN:
        if (MulDiv(GET_Y_LPARAM(lp), 96, panelDpi(h)) < 55 && hit(h, lp) == None) {
            ReleaseCapture();
            SendMessageW(h, WM_NCLBUTTONDOWN, HTCAPTION, 0);
        }
        return 0;
    case WM_LBUTTONUP:
        action(hit(h, lp));
        return 0;
    case WM_MOUSEMOVE: {
        auto b = hit(h, lp);
        if (b != view.hover) {
            view.hover = b;
            watchLeave(h);
            invalidate(h);
        }
        if (b != None) SetCursor(LoadCursorW(nullptr, IDC_HAND));
        return 0;
    }
    case WM_MOUSELEAVE:
        view.hover = None;
        invalidate(h);
        return 0;
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE)
            action(Close);
        else if (wp == VK_TAB) {
            int dir = (GetKeyState(VK_SHIFT) < 0) ? -1 : 1;
            view.keyboard = (Button)(1 + (view.keyboard - 1 + dir + End - 1) % (End - 1));
            invalidate(h);
        } else if (wp == VK_SPACE || wp == VK_RETURN)
            action(view.keyboard);
        return 0;
    case WM_HOTKEY:
        cycle();
        return 0;
    case trayEvent:
        if (lp == WM_LBUTTONUP)
            showPanel();
        else if (lp == WM_RBUTTONUP)
            context(nullptr);
        return 0;
    case openPanel:
        showPanel();
        return 0;
    case WM_APP + 32:
        if (!sandbox) return 0;
        if (wp == 3 && lp >= 0 && lp <= 2) {
            setLanguage(ui::decode(static_cast<unsigned>(lp)));
            return static_cast<LRESULT>(ui::preference);
        }
        if (wp == 1) {
            groupApplications(lp != 0);
            sync(true);
            return view.group;
        }
        if (wp == 2) {
            int count = 0;
            for (auto &tile : tiles)
                if (tile.backThumb) count++;
            return count;
        }
        return 0;
    case WM_APP + 31:
        if (!sandbox) return 0;
        switch (wp) {
        case 1:
            return stats.armed;
        case 2:
            return stats.cleared;
        case 3:
            return stats.fallback;
        case 4:
            return stats.external;
        case 5:
            stats.reject = lp != 0;
            return 1;
        case 6:
            return nativeTimer;
        case 7:
            return stats.resetErrors;
        }
        return 0;
    case WM_APP + 30:
        if (!sandbox) return 0;
        if (wp == 0) return (LRESULT)traceSize;
        if (wp >= traceSize) return 0;
        return (LRESULT)std::lround(1000 * (frameTimes[wp] - frameTimes[wp - 1]));
    case foregroundChanged:
        foregroundPosted = false;
        foreground();
        return 0;
    case motion::Clock::frame:
        if (!closing) advance();
        return 0;
    case WM_TIMER:
        if (wp == NativeReset) {
            sweepNative();
            return 0;
        }
        if (wp == Sync || wp == Recheck) {
            KillTimer(h, wp);
            if (wp == Sync) queued = false;
            sync();
        } else if (wp == Edge && !drag.tile && edgeTimer)
            edgeCheck();
        else if (wp == motion::Clock::fallback)
            advance();
        return 0;
    case WM_CLOSE:
        action(Quit);
        return 0;
    case WM_ENDSESSION:
        if (wp) {
            sweepNative(true);
            releaseAll();
        }
        return 0;
    case WM_DESTROY:
        shutdown();
        return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}
void CALLBACK events(HWINEVENTHOOK, DWORD ev, HWND h, LONG obj, LONG child, DWORD, DWORD) {
    if (closing || !h || child != CHILDID_SELF || obj != OBJID_WINDOW) return;
    if (!view.enabled && !IsWindowVisible(panel)) return;
    if (ev == EVENT_SYSTEM_MINIMIZESTART || ev == EVENT_SYSTEM_MINIMIZEEND) {
        if (auto w = lookup(h)) {
            if (ev == EVENT_SYSTEM_MINIMIZESTART) {
                w->knownMinimized = true;
                if (!w->quietSince || w->wantIconic) w->customRestoreUntil = 0;
            } else
                w->restoringUntil = GetTickCount64() + 350;
        }
    }
    if (ev == EVENT_OBJECT_LOCATIONCHANGE) {
        if (h != GetForegroundWindow()) return;
        if (GetAsyncKeyState(VK_LBUTTON) < 0) return; // MOVESIZEEND handles dragging.
    }
    if (ev == EVENT_OBJECT_DESTROY || ev == EVENT_OBJECT_NAMECHANGE) {
        bool found = false;
        for (auto &w : windows)
            if (w->h == h) {
                found = true;
                break;
            }
        if (!found) return;
    } else if (ev != EVENT_SYSTEM_FOREGROUND && (GetWindowLongPtrW(h, GWL_STYLE) & WS_CHILD))
        return;
    if (ev == EVENT_SYSTEM_FOREGROUND) {
        if (!foregroundPosted) foregroundPosted = PostMessageW(panel, foregroundChanged, 0, 0) != FALSE;
    } else
        requestSync(75);
}
void watchForeground(HWND fg) {
    DWORD pid = 0;
    auto tid = fg ? GetWindowThreadProcessId(fg, &pid) : 0;
    if (pid == ourPid || tid == watchedThread) return;
    if (geometryHook) UnhookWinEvent(geometryHook);
    watchedThread = tid;
    geometryHook = tid ? SetWinEventHook(EVENT_OBJECT_LOCATIONCHANGE, EVENT_OBJECT_LOCATIONCHANGE, nullptr,
                                         events, pid, tid, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS)
                       : nullptr;
}
bool hook(DWORD lo, DWORD hi) {
    auto h = SetWinEventHook(lo, hi, nullptr, events, 0, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    if (h) hooks.push_back(h);
    return h != nullptr;
}
bool makeClass(const wchar_t *name, WNDPROC proc, LPCWSTR cursor) {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof wc;
    wc.hInstance = instance;
    wc.lpszClassName = name;
    wc.lpfnWndProc = proc;
    wc.hCursor = LoadCursorW(nullptr, cursor);
    wc.hIcon = view.logo;
    wc.hIconSm = view.logo;
    return RegisterClassExW(&wc) != 0;
}
int run(bool background) {
    loadPrefs();
    metrics();
    view.logo = (HICON)LoadImageW(instance, MAKEINTRESOURCEW(101), IMAGE_ICON, 48, 48, LR_SHARED);
    auto name = sandbox ? testClass : panelClass;
    if (!makeClass(name, panelProc, IDC_ARROW) || !makeClass(tileClass, cardProc, IDC_HAND)) return 1;
    auto scale = fitDpi(dpi, work);
    int w = scaled(panelWidth, scale), h = scaled(panelHeight, scale);
    panel = CreateWindowExW(WS_EX_APPWINDOW, name, ui::name(), WS_POPUP | WS_SYSMENU | WS_MINIMIZEBOX,
                            (work.left + work.right - w) / 2,
                            std::max((int)work.top, (int)(work.top + work.bottom - h) / 2), w, h, nullptr,
                            nullptr, instance, nullptr);
    if (!panel) return 2;
    DWM_WINDOW_CORNER_PREFERENCE corner = DWMWCP_ROUND;
    DwmSetWindowAttribute(panel, DWMWA_WINDOW_CORNER_PREFERENCE, &corner, sizeof corner);
    for (auto &t : tiles) {
        t.h = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TOPMOST, tileClass, L"", WS_POPUP,
                              0, 0, 1, 1, nullptr, nullptr, instance, &t);
        BOOL noFade = TRUE;
        if (t.h) DwmSetWindowAttribute(t.h, DWMWA_TRANSITIONS_FORCEDISABLED, &noFade, sizeof noFade);
        if (!t.h) {
            DestroyWindow(panel);
            return 3;
        }
    }
    if (!hook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND)) {
        MessageBoxW(nullptr,
                    pick(L"无法监听前台窗口，窗翎将退出。",
                         L"PanePlume could not monitor window changes and will close."),
                    ui::name(), MB_ICONERROR);
        DestroyWindow(panel);
        return 4;
    }
    hook(EVENT_SYSTEM_MINIMIZESTART, EVENT_SYSTEM_MINIMIZEEND);
    hook(EVENT_SYSTEM_MOVESIZEEND, EVENT_SYSTEM_MOVESIZEEND);
    hook(EVENT_OBJECT_DESTROY, EVENT_OBJECT_HIDE);
    hook(EVENT_OBJECT_NAMECHANGE, EVENT_OBJECT_NAMECHANGE);
    hook(EVENT_OBJECT_CLOAKED, EVENT_OBJECT_UNCLOAKED);
    taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    tray(NIM_ADD);
    hotkey();
    sync(true);
    if (sandbox)
        ShowWindow(panel, SW_SHOWNOACTIVATE);
    else if (!background || !trayOk)
        showPanel();
    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}
} // namespace
int WINAPI wWinMain(HINSTANCE app, HINSTANCE, PWSTR args, int) {
    // The UI contains no text inputs. Do not load IMEs into the UI thread.
    ImmDisableIME((DWORD)-1);
    instance = app;
    sandbox = !wcscmp(args, L"--sandbox");
    HANDLE single =
        CreateMutexW(nullptr, FALSE, sandbox ? L"Local\\PanePlume.Sandbox" : L"Local\\SideStage.Desktop");
    if (!single) return 1;
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND h = FindWindowW(sandbox ? testClass : panelClass, nullptr);
        if (h) {
            DWORD pid = 0;
            GetWindowThreadProcessId(h, &pid);
            AllowSetForegroundWindow(pid);
            PostMessageW(h, openPanel, 0, 0);
        }
        CloseHandle(single);
        return 0;
    }
    ULONG_PTR token = 0;
    Gdiplus::GdiplusStartupInput startup;
    if (Gdiplus::GdiplusStartup(&token, &startup, nullptr) != Gdiplus::Ok) return 2;
    int result = run(!wcscmp(args, L"--tray"));
    Gdiplus::GdiplusShutdown(token);
    CloseHandle(single);
    return result;
}
