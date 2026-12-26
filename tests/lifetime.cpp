// Isolated build validation. Runs only our --sandbox fixture on a new, non-input desktop.
#include <windows.h>
#include <psapi.h>
#include <string>
#include <vector>
#include <cstdio>
#include <algorithm>

namespace {
HANDLE proc;
DWORD processId;
HWND panel;
ULONGLONG epoch;
int failures;
struct Counters {
    ULONGLONG ms, cpu;
    SIZE_T priv, ws;
    DWORD user, gdi, handles;
};
void fail(const char *message) {
    std::fprintf(stderr, "FAIL %s (error %lu)\n", message, GetLastError());
    std::fflush(stderr);
    ++failures;
}
void pump(DWORD ms) {
    ULONGLONG until = GetTickCount64() + ms;
    for (;;) {
        MSG m{};
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
        const auto now = GetTickCount64();
        if (now >= until) break;
        if (MsgWaitForMultipleObjectsEx(1, &proc, static_cast<DWORD>(until - now), QS_ALLINPUT,
                                        MWMO_INPUTAVAILABLE) == WAIT_OBJECT_0)
            break;
    }
}
bool owned(HWND w) {
    DWORD p = 0;
    return w && GetWindowThreadProcessId(w, &p) && p == processId;
}
int cardCount() {
    int n = 0;
    HWND card = nullptr;
    while ((card = FindWindowExW(nullptr, card, L"SideStage.Card", nullptr))) {
        if (owned(card) && IsWindowVisible(card)) ++n;
    }
    return n;
}
bool verifyLanguage(int choice, const wchar_t *expected) {
    DWORD_PTR result = 0;
    wchar_t caption[80]{};
    if (!owned(panel) ||
        !SendMessageTimeoutW(panel, WM_APP + 32, 3, choice, SMTO_ABORTIFHUNG | SMTO_ERRORONEXIT, 2000,
                             &result) ||
        result != static_cast<DWORD_PTR>(choice) || !GetWindowTextW(panel, caption, 80))
        return false;
    return wcscmp(caption, expected) == 0;
}
bool responding() {
    DWORD_PTR value = 0;
    return owned(panel) &&
           SendMessageTimeoutW(panel, WM_NULL, 0, 0, SMTO_ABORTIFHUNG | SMTO_ERRORONEXIT, 2000, &value) != 0;
}
int groupCount(bool merged) {
    DWORD_PTR value = 0;
    if (owned(panel) && SendMessageTimeoutW(panel, WM_APP + 32, 1, merged ? 1 : 0,
                                            SMTO_ABORTIFHUNG | SMTO_ERRORONEXIT, 2500, &value))
        return (int)value;
    return -1;
}
HWND fixture(int index) {
    std::wstring caption = L"QA " + std::to_wstring(index);
    HWND w = CreateWindowExW(0, L"SideStage.TestWindow", caption.c_str(), WS_OVERLAPPEDWINDOW,
                             45 + 19 * (index % 12), 45 + 13 * (index % 12), 465, 290, nullptr, nullptr,
                             GetModuleHandleW(nullptr), nullptr);
    if (w) ShowWindow(w, SW_SHOWNOACTIVATE);
    return w;
}
ULONGLONG ticks(FILETIME t) { return ((ULONGLONG)t.dwHighDateTime << 32) | t.dwLowDateTime; }
Counters observe(const char *phase, int round) {
    PROCESS_MEMORY_COUNTERS_EX mem{};
    mem.cb = sizeof(mem);
    FILETIME born{}, done{}, kernel{}, user{};
    DWORD handles = 0;
    if (!GetProcessMemoryInfo(proc, reinterpret_cast<PROCESS_MEMORY_COUNTERS *>(&mem), sizeof(mem)) ||
        !GetProcessTimes(proc, &born, &done, &kernel, &user) || !GetProcessHandleCount(proc, &handles))
        fail("counter collection");
    Counters c{GetTickCount64() - epoch,
               ticks(kernel) + ticks(user),
               mem.PrivateUsage,
               mem.WorkingSetSize,
               GetGuiResources(proc, GR_USEROBJECTS),
               GetGuiResources(proc, GR_GDIOBJECTS),
               handles};
    printf("%s,%d,%llu,%llu,%zu,%zu,%lu,%lu,%lu,%d\n", phase, round, c.ms, c.cpu, c.priv, c.ws, c.user, c.gdi,
           c.handles, cardCount());
    fflush(stdout);
    return c;
}
} // namespace
int wmain(int argc, wchar_t **argv) {
    if (argc != 4) return 2;
    const int rounds = _wtoi(argv[2]), idle = _wtoi(argv[3]);
    if (rounds < 1 || rounds > 3000 || idle < 2 || idle > 7200) return 3;
    std::wstring exe = argv[1];
    if (exe.size() < 13 || exe.substr(exe.size() - 13) != L"PanePlume.exe") return 4;
    wchar_t name[100];
    swprintf_s(name, L"PanePlume_QA_%lu_%llu", GetCurrentProcessId(), GetTickCount64());
    HDESK original = GetThreadDesktop(GetCurrentThreadId());
    constexpr ACCESS_MASK rights = DESKTOP_CREATEWINDOW | DESKTOP_ENUMERATE | DESKTOP_READOBJECTS |
                                   DESKTOP_WRITEOBJECTS | DESKTOP_HOOKCONTROL | DESKTOP_CREATEMENU;
    HDESK isolated = CreateDesktopW(name, nullptr, nullptr, 0, rights, nullptr);
    if (!isolated || !SetThreadDesktop(isolated)) {
        fail("test desktop unavailable");
        return 5;
    }
    if (GetThreadDesktop(GetCurrentThreadId()) == original) {
        fail("not isolated");
        return 6;
    }
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    WNDCLASSW wc{};
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hIcon = LoadIconW(nullptr, IDI_INFORMATION);
    wc.lpszClassName = L"SideStage.TestWindow";
    if (!RegisterClassW(&wc)) return 7;
    auto job = CreateJobObjectW(nullptr, nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (!job || !SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof(limits)))
        return 8;
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.lpDesktop = name;
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};
    auto command = L"\"" + exe + L"\" --sandbox";
    if (!CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, FALSE,
                        CREATE_SUSPENDED | CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        fail("launch sandbox");
        return 9;
    }
    if (!AssignProcessToJobObject(job, pi.hProcess)) {
        fail("attach test child");
        TerminateProcess(pi.hProcess, 9);
        return 10;
    }
    proc = pi.hProcess;
    processId = pi.dwProcessId;
    epoch = GetTickCount64();
    ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);
    for (int i = 0; i < 80 && !owned(panel); ++i) {
        if (WaitForSingleObject(proc, 0) != WAIT_TIMEOUT) break;
        pump(100);
        panel = FindWindowW(L"SideStage.Sandbox", nullptr);
    }
    if (!responding()) {
        DWORD result = 0;
        GetExitCodeProcess(proc, &result);
        fprintf(stderr, "no sandbox child; exit=%lu\n", result);
        return 11;
    }
    wchar_t initial[80]{};
    if (!GetWindowTextW(panel, initial, 80) || !verifyLanguage(1, L"PanePlume") ||
        !verifyLanguage(2, L"窗翎") || !verifyLanguage(0, initial)) {
        fail("language change did not update the window title");
        return 15;
    }
    std::vector<HWND> base;
    for (int i = 0; i < 4; i++) {
        if (HWND w = fixture(i)) base.push_back(w);
    }
    if (base.size() != 4) {
        fail("cannot create fixture");
        return 12;
    }
    pump(800);
    printf("phase,round,elapsed_ms,cpu_100ns,private_bytes,working_set_bytes,user,gdi,handles,cards\n");
    int grouped = groupCount(true), split = groupCount(false);
    pump(900);
    observe("initial", 0);
    if (grouped != 4 || split != 1 || cardCount() < 1) {
        fprintf(stderr, "expected merge=4 split=1; observed %d, %d, %d cards\n", grouped, split, cardCount());
        return 13;
    }
    int created = 0, events = 0;
    for (int i = 0; i < rounds && !failures; i++) {
        std::vector<HWND> burst;
        for (int j = 0; j < 8; j++) {
            auto w = fixture(4 + 8 * i + j);
            if (w) {
                burst.push_back(w);
                ++created;
            } else
                fail("create test window");
        }
        pump(240);
        if (cardCount() > 3) ++events;
        if (groupCount(true) != 12 || groupCount(false) != 1) {
            fail("incorrect grouping at peak");
            break;
        }
        pump(150);
        for (auto w : burst)
            if (!DestroyWindow(w)) fail("destroy test window");
        pump(300);
        if ((i + 1) % 10 == 0 || (i + 1) == rounds || i == 0) {
            if (!verifyLanguage(2, L"窗翎") || !verifyLanguage(1, L"PanePlume") ||
                !verifyLanguage(0, initial)) {
                fail("language cycle");
                break;
            }
            pump(370);
            if (!responding() || groupCount(true) != 4 || groupCount(false) != 1) {
                fail("incorrect grouping after disposal");
                break;
            }
            pump(450);
            observe("churn", i + 1);
        }
    }
    if (created != rounds * 8 || events == 0) fail("no measurable fixture activity");
    pump(1600);
    observe("settled", rounds);
    if (!failures) {
        int passed = 0;
        while (passed < idle) {
            int sec = std::min(30, idle - passed);
            pump(1000u * sec);
            passed += sec;
            if (!responding() || cardCount() == 0) {
                fail("idle liveness");
                break;
            }
            observe("idle", passed);
        }
    }
    for (auto w : base)
        DestroyWindow(w);
    pump(1200);
    observe("empty", rounds);
    if (cardCount() != 0) fail("stale cards");
    if (owned(panel)) PostMessageW(panel, WM_CLOSE, 0, 0);
    pump(4000);
    DWORD code = STILL_ACTIVE;
    GetExitCodeProcess(proc, &code);
    if (code != 0) fail("unexpected test child exit");
    fprintf(stderr, "rounds=%d created=%d peak_card_observations=%d child_exit=%lu failures=%d\n", rounds,
            created, events, code, failures);
    CloseHandle(pi.hProcess);
    CloseHandle(job);
    UnregisterClassW(wc.lpszClassName, wc.hInstance);
    SetThreadDesktop(original);
    CloseDesktop(isolated);
    return failures ? 14 : 0;
}
