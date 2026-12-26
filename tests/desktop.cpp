#include "../src/paint.h"
#include <windowsx.h>
#include <dwmapi.h>
#include <psapi.h>
#include <cstdio>
#include <vector>
#include <algorithm>
#include <cmath>

namespace {
int failures = 0;
PROCESS_INFORMATION app{};
HWND panel;
bool legacy = false;
void reportFocus() {
    auto focus = GetForegroundWindow();
    DWORD pid = 0;
    GetWindowThreadProcessId(focus, &pid);
    wchar_t cls[128]{};
    GetClassNameW(focus, cls, 128);
    printf("foreground=%p process=%lu class=%ls (fixture PID %lu)\n", focus, pid, cls, GetCurrentProcessId());
}
void check(bool ok, const char *message) {
    printf("%s %s\n", ok ? "PASS" : "FAIL", message);
    fflush(stdout);
    if (!ok) {
        failures++;
        reportFocus();
    }
}
void waitFor(DWORD ms) {
    ULONGLONG until = GetTickCount64() + ms;
    do {
        MSG m{};
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
        Sleep(4);
    } while (GetTickCount64() < until);
}
LRESULT CALLBACK fixture(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_PAINT) {
        PAINTSTRUCT ps{};
        auto dc = BeginPaint(h, &ps);
        RECT r;
        GetClientRect(h, &r);
        HBRUSH b = CreateSolidBrush(RGB(28, 152, 192));
        FillRect(dc, &r, b);
        DeleteObject(b);
        EndPaint(h, &ps);
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
HWND create(int i, DWORD ex = 0) {
    auto name = L"Fixture " + std::to_wstring(i);
    return CreateWindowExW(ex, L"SideStage.TestWindow", name.c_str(), WS_OVERLAPPEDWINDOW | WS_VISIBLE,
                           400 + 24 * i, 150 + 24 * i, 560, 360, nullptr, nullptr, GetModuleHandleW(nullptr),
                           nullptr);
}
HWND findCard(int i) {
    auto title = L"Fixture " + std::to_wstring(i);
    HWND h = nullptr;
    while ((h = FindWindowExW(nullptr, h, L"SideStage.Card", title.c_str()))) {
        DWORD p = 0;
        GetWindowThreadProcessId(h, &p);
        if (app.dwProcessId == p && IsWindowVisible(h)) return h;
    }
    return nullptr;
}
void click(Button b) {
    auto r = buttons[b];
    if (b == Split && legacy) r.y -= 114;
    RECT rect{};
    GetClientRect(panel, &rect);
    auto dpi = MulDiv(rect.right, 96, panelWidth);
    PostMessageW(panel, WM_LBUTTONUP, 0, MAKELPARAM(scaled(r.x + 5, dpi), scaled(r.y + 5, dpi)));
    waitFor(350);
}
LRESULT stat(WPARAM code, LPARAM setting = 0) { return SendMessageW(panel, WM_APP + 31, code, setting); }
bool clean() { return stat(1) == stat(2) && !stat(6) && !stat(7); }
void choose(int i, bool join = false, bool drag = false) {
    auto t = findCard(i);
    check(t != nullptr, "selected card exists");
    if (t) {
        if (!AllowSetForegroundWindow(app.dwProcessId)) reportFocus();
        UINT dpi = GetDpiForWindow(t);
        int x = scaled(98, dpi), y = scaled(45, dpi);
        PostMessageW(t, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(x, y));
        if (drag) PostMessageW(t, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(x + scaled(75, dpi), y));
        PostMessageW(t, WM_LBUTTONUP, join ? MK_SHIFT : 0, MAKELPARAM(x, y));
        waitFor(425);
    }
}
void screenshot(HWND h, const wchar_t *name) {
    RECT rect;
    GetClientRect(h, &rect);
    int w = rect.right, ht = rect.bottom;
    POINT origin{};
    ClientToScreen(h, &origin);
    auto dc = GetDC(nullptr);
    auto mem = CreateCompatibleDC(dc);
    BITMAPINFO info{};
    auto &bi = info.bmiHeader;
    bi.biSize = sizeof bi;
    bi.biWidth = w;
    bi.biHeight = -ht;
    bi.biPlanes = 1;
    bi.biBitCount = 32;
    bi.biCompression = BI_RGB;
    void *pixels = nullptr;
    auto bmp = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
    auto prev = SelectObject(mem, bmp);
    if (h == panel) {
        PrintWindow(h, mem, PW_CLIENTONLY | PW_RENDERFULLCONTENT);
    } else
        BitBlt(mem, 0, 0, w, ht, dc, origin.x, origin.y, SRCCOPY | CAPTUREBLT);
    GdiFlush();
    BITMAPFILEHEADER bf{};
    bf.bfType = 0x4d42;
    bf.bfOffBits = sizeof bf + sizeof bi;
    bf.bfSize = bf.bfOffBits + w * ht * 4;
    FILE *out = nullptr;
    if (!_wfopen_s(&out, name, L"wb")) {
        fwrite(&bf, sizeof bf, 1, out);
        fwrite(&bi, sizeof bi, 1, out);
        fwrite(pixels, 4, (size_t)w * ht, out);
        fclose(out);
    }
    SelectObject(mem, prev);
    DeleteObject(bmp);
    DeleteDC(mem);
    ReleaseDC(nullptr, dc);
}
ULONGLONG cpu() {
    FILETIME c, e, k, u;
    GetProcessTimes(app.hProcess, &c, &e, &k, &u);
    auto time = [](FILETIME x) { return ((ULONGLONG)x.dwHighDateTime << 32) + x.dwLowDateTime; };
    return time(k) + time(u);
}
void sample(const char *phase) {
    auto a = cpu(), now = GetTickCount64();
    waitFor(2500);
    auto delta = cpu() - a;
    PROCESS_MEMORY_COUNTERS_EX p{};
    GetProcessMemoryInfo(app.hProcess, (PROCESS_MEMORY_COUNTERS *)&p, sizeof p);
    printf("%s: %.2f MiB working set, %.2f MiB private commit, %llu ms CPU / %llu ms, %lu GDI, %lu USER\n",
           phase, p.WorkingSetSize / 1048576., p.PrivateUsage / 1048576., delta / 10000,
           GetTickCount64() - now, GetGuiResources(app.hProcess, GR_GDIOBJECTS),
           GetGuiResources(app.hProcess, GR_USEROBJECTS));
}
} // namespace
int wmain(int argc, wchar_t **argv) {
    const bool baseline = argc == 2 && !wcscmp(argv[1], L"--baseline");
    legacy = baseline;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    WNDCLASSW wc{};
    wc.lpfnWndProc = fixture;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hIcon = LoadIconW(nullptr, IDI_INFORMATION);
    wc.lpszClassName = L"SideStage.TestWindow";
    if (!RegisterClassW(&wc)) return 1;
    auto a = create(1), b = create(2), c = create(3), d = create(4), tool = create(5, WS_EX_TOOLWINDOW);
    ShowWindow(d, SW_MINIMIZE);
    SetForegroundWindow(a);
    waitFor(300);
    if (GetForegroundWindow() != a) {
        printf("Waiting for Fixture 1 to receive focus...\n");
        fflush(stdout);
        for (int i = 0; i < 1200 && GetForegroundWindow() != a && IsWindow(a); i++)
            waitFor(50);
        if (GetForegroundWindow() != a) return 10;
    }

    STARTUPINFOW startup{};
    startup.cb = sizeof startup;
    wchar_t cmd[256]{};
    wcscpy_s(cmd, baseline ? L"发布\\SideStage-0.1.0\\SideStage.exe --sandbox"
                           : L"build\\PanePlume.exe --sandbox");
    if (!CreateProcessW(nullptr, cmd, nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &app)) return 2;
    waitFor(850);
    panel = FindWindowW(L"SideStage.Sandbox", nullptr);
    if (!panel) return 3;
    DWORD pid = 0;
    GetWindowThreadProcessId(panel, &pid);
    if (pid != app.dwProcessId) return 4;
    screenshot(panel, L"build\\panel.bmp");

    SetForegroundWindow(a);
    click(Close);
    SetForegroundWindow(a);
    waitFor(420);
    printf("dpi %u, foreground %p, expected %p\n", GetDpiForWindow(panel), GetForegroundWindow(), a);
    check(!findCard(1) && findCard(2) && findCard(3) && findCard(4),
          "card order excludes active window, includes minimized");
    check(!findCard(5), "tool window excluded");
    if (auto t = findCard(2)) {
        screenshot(t, L"build\\card.bmp");
        auto dc = GetDC(nullptr);
        RECT r;
        GetWindowRect(t, &r);
        auto pixel = GetPixel(dc, (r.left + r.right) / 2, (2 * r.top + r.bottom) / 3);
        ReleaseDC(nullptr, dc);
        printf("preview pixel: %06lx\n", pixel);
        check(pixel == RGB(28, 152, 192), "DWM renders test window pixels");
    }
    check(!IsIconic(b) && !IsIconic(c) && IsIconic(d), "switch-only mode preserves initial visibility");
    if (!baseline) {
        check(SendMessageW(panel, WM_APP + 32, 1, 1) == 4, "group same app");
        check(SendMessageW(panel, WM_APP + 32, 1, 0) == 1, "split same app");
        waitFor(230);
    }
    ShowWindow(b, SW_MAXIMIZE);
    SetForegroundWindow(a);
    waitFor(350);
    click(Focus);
    check(!IsIconic(a) && IsIconic(b) && IsIconic(c) && !IsIconic(tool),
          "focus minimizes only background windows");
    click(Enabled);
    check(IsZoomed(b) && !IsIconic(b), "pause preserves maximized placement");
    click(Enabled);
    choose(2);
    check(!IsIconic(b) && IsIconic(a) && GetForegroundWindow() == b, "switch to minimized window");
    check(IsZoomed(b), "selected window preserves maximized placement");
    ANIMATIONINFO animations{sizeof(ANIMATIONINFO), TRUE};
    SystemParametersInfoW(SPI_GETANIMATION, sizeof(animations), &animations, 0);
    bool native = animations.iMinAnimate != FALSE;
    if (!baseline) {
        check(!stat(1) && (!native || (stat(3) > 0 && stat(4) > 0)),
              "default yields both directions to Windows on restore");
        click(PreferStage);
    }
    ShowWindow(b, SW_RESTORE);
    waitFor(200);
    choose(1, true);
    check(!IsIconic(a) && !IsIconic(b) && IsIconic(c) && !findCard(2), "shift-click groups two windows");
    choose(3);
    check(IsIconic(b) && IsIconic(a) && !IsIconic(c), "switch away from group");
    if (!baseline) {
        check(SendMessageW(panel, WM_APP + 32, 2, 0) == 1, "stacked live group thumbnails");
        if (auto card = findCard(1)) screenshot(card, L"build\\group.bmp");
    }
    choose(1);
    check(!IsIconic(a) && !IsIconic(b) && IsIconic(c), "restore whole group");
    click(Split);
    check(!IsIconic(a) && IsIconic(b) && findCard(2), "split group");
    choose(2, false, true);
    check(!IsIconic(a) && !IsIconic(b) && !findCard(1), "drag into current group");
    click(Split);
    click(Enabled);
    check(!IsIconic(b) && !IsIconic(c) && IsIconic(d) && !findCard(2), "pause restores only managed windows");
    SetForegroundWindow(a);
    waitFor(280);
    click(Enabled);
    click(Right);
    RECT r{};
    auto t = findCard(2);
    check(t && GetWindowRect(t, &r) && r.left > GetSystemMetrics(SM_CXSCREEN) / 2, "move rail to right");
    click(Left);
    sample("visible");
    if (!baseline) {
        check((!native || stat(1) > 0) && clean(), "per-window suppression restored and timer stopped");
        if (native) {
            auto prior = stat(1), skips = stat(3), yields = stat(4);
            stat(5, 1);
            choose(2);
            check(prior == stat(1) && stat(3) > skips && stat(4) > yields && IsIconic(a) && !IsIconic(b) &&
                      clean(),
                  "denied DWM writes fall back to native transitions");
            stat(5, 0);
            choose(1);
            check(stat(1) >= prior + 2 && clean(), "minimize and restore both controlled on next switch");
        }
    }
    auto yieldedBefore = stat(4);
    SetForegroundWindow(b);
    ShowWindow(b, SW_RESTORE);
    waitFor(400);
    check(IsIconic(a) && !IsIconic(b), "native restore activates stage");
    if (!baseline && native)
        check(stat(4) > yieldedBefore, "external restore skips duplicate incoming transition");
    ShowWindow(a, SW_RESTORE);
    waitFor(400);
    if (!baseline) {
        auto inspect = [&](int id, const char *label) {
            auto t = findCard(id);
            if (!t) {
                check(false, "missing animation source");
                return 0;
            }
            AllowSetForegroundWindow(app.dwProcessId);
            PostMessageW(t, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(45, 45));
            PostMessageW(t, WM_LBUTTONUP, 0, MAKELPARAM(45, 45));
            waitFor(91);
            auto overlay = FindWindowW(L"SideStage.Transition", nullptr);
            bool visible = overlay && IsWindowVisible(overlay);
            if (visible && id == 2) {
                // Sample the gap between the rail and both fixtures. Only a moving
                // DWM thumbnail can put the fixture's solid fill in this area.
                bool painted = false;
                HDC dc = GetDC(nullptr);
                for (int n = 0; n < 4 && !painted; n++) {
                    COLORREF pixel = GetPixel(dc, 390, 398);
                    painted = std::abs(GetRValue(pixel) - 28) < 5 && std::abs(GetGValue(pixel) - 152) < 5 &&
                              std::abs(GetBValue(pixel) - 192) < 5;
                    if (!painted) waitFor(10);
                }
                ReleaseDC(nullptr, dc);
                if (GetSystemMetrics(SM_CXSCREEN) == 2560 && GetSystemMetrics(SM_CYSCREEN) == 1600 &&
                    GetDpiForWindow(panel) == 144)
                    check(painted, "animated preview pixel crosses the gap");
            }
            HWND hit = WindowFromPoint({650, 380});
            check(hit != overlay, "overlay passes through hit tests");
            waitFor(270);
            check(!IsWindowVisible(overlay), "overlay hidden after transition");
            int frames = visible ? (int)SendMessageW(panel, WM_APP + 30, 0, 0) : 0;
            printf("%s %d ticks; intervals (ms):", label, frames);
            for (int k = 1; k < frames; k++)
                printf(" %.1f", (double)SendMessageW(panel, WM_APP + 30, k, 0) / 1000.);
            printf("\n");
            return frames;
        };
        auto preserved = findCard(3);
        int natural = inspect(2, "natural");
        check(preserved && preserved == findCard(3), "preserved unchanged thumbnail HWND");
        click(Quick);
        int quick = inspect(1, "quick");
        click(Still);
        int instant = inspect(2, "off");
        check(natural >= 6 && quick >= 3 && quick < natural && !instant, "motion presets and cleanup");
        click(Natural);
        choose(1);
    }
    std::vector<double> latency;
    LARGE_INTEGER freq{};
    QueryPerformanceFrequency(&freq);
    auto startCpu = cpu(), startWall = GetTickCount64();
    ULONG64 cycles0 = 0, cycles1 = 0;
    QueryProcessCycleTime(app.hProcess, &cycles0);
    for (int i = 0; i < 60; i++) {
        HWND target = i % 2 ? a : b, previous = i % 2 ? b : a;
        auto tile = findCard(i % 2 ? 1 : 2);
        if (!tile) {
            printf("Missing card at %d. foreground=%p previous=%p target=%p\n", i, GetForegroundWindow(),
                   previous, target);
            break;
        }
        AllowSetForegroundWindow(app.dwProcessId);
        LARGE_INTEGER start, end;
        QueryPerformanceCounter(&start);
        PostMessageW(tile, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(45, 45));
        PostMessageW(tile, WM_LBUTTONUP, 0, MAKELPARAM(45, 45));
        auto done = [&]() {
            return GetForegroundWindow() == target && !IsIconic(target) && IsIconic(previous);
        };
        for (int j = 0; j < 120 && !done(); j++)
            waitFor(2);
        QueryPerformanceCounter(&end);
        if (!done()) {
            printf("Switch timeout at %d. foreground=%p target=%p iconic=%d previous=%p iconic=%d\n", i,
                   GetForegroundWindow(), target, IsIconic(target), previous, IsIconic(previous));
            break;
        }
        latency.push_back(1000. * (end.QuadPart - start.QuadPart) / freq.QuadPart);
        waitFor(65);
    }
    waitFor(320);
    QueryProcessCycleTime(app.hProcess, &cycles1);
    printf("burst: %.2f ms CPU / %llu ms wall, %llu cycles\n", (cpu() - startCpu) / 10000.,
           GetTickCount64() - startWall, cycles1 - cycles0);
    check(latency.size() == 60, "60 consecutive alternating switches");
    if (!latency.empty()) {
        std::sort(latency.begin(), latency.end());
        printf("state transition n=%zu p50=%.1f ms, p95=%.1f ms, max=%.1f ms\n", latency.size(),
               latency[latency.size() / 2], latency[(latency.size() * 95 - 1) / 100], latency.back());
    }
    if (!baseline) {
        printf("DWM temporary changes=%lld clears=%lld reset errors=%lld\n", stat(1), stat(2), stat(7));
        check(clean(), "all native overrides balanced after interrupted transitions");
    }
    auto user = GetGuiResources(app.hProcess, GR_USEROBJECTS);
    auto gdi = GetGuiResources(app.hProcess, GR_GDIOBJECTS);
    for (int i = 0; i < 40; i++) {
        auto hw = create(6);
        waitFor(100);
        DestroyWindow(hw);
        waitFor(100);
    }
    waitFor(400);
    check(GetGuiResources(app.hProcess, GR_GDIOBJECTS) <= gdi + 4 && !findCard(6),
          "40 create/destroy cycles release handles");
    printf("USER before and after churn: %lu %lu\n", user, GetGuiResources(app.hProcess, GR_USEROBJECTS));
    check(GetGuiResources(app.hProcess, GR_USEROBJECTS) <= user + 4, "USER objects stable");
    ShowWindow(a, SW_RESTORE);
    SetForegroundWindow(a);
    waitFor(450);
    click(Smart);
    waitFor(300);
    ShowWindow(a, SW_MAXIMIZE);
    waitFor(550);
    POINT pointer{};
    GetCursorPos(&pointer);
    printf("Maximized check foreground=%p expected=%p maximized=%d edge=%d\n", GetForegroundWindow(), a,
           IsZoomed(a), pointer.x < 8);
    check(!findCard(2) && !findCard(3), "maximized window hides rail");
    sample("hidden");
    if (!baseline) {
        click(Smart);
        click(Enabled);
        PostMessageW(panel, WM_LBUTTONUP, 0,
                     MAKELPARAM(scaled(buttons[Enabled].x + 6, GetDpiForWindow(panel)),
                                scaled(buttons[Enabled].y + 6, GetDpiForWindow(panel))));
    }
    PostMessageW(panel, WM_CLOSE, 0, 0);
    waitFor(650);
    DWORD code = 0;
    GetExitCodeProcess(app.hProcess, &code);
    check(code == 0 && !IsIconic(b) && !IsIconic(c) && IsIconic(d), "exit restores only managed windows");
    CloseHandle(app.hProcess);
    CloseHandle(app.hThread);
    for (auto h : {a, b, c, d, tool})
        DestroyWindow(h);
    printf("%d failures\n", failures);
    return failures;
}
