#pragma once
#include <windows.h>
#include <string>
#include <array>

constexpr int panelWidth = 484, panelHeight = 697, cardWidth = 158, cardHeight = 112;
enum Button {
    None,
    LanguageMenu,
    Minimize,
    Close,
    Enabled,
    Focus,
    Smart,
    Left,
    Right,
    Startup,
    Natural,
    Quick,
    Still,
    PreferStage,
    Split,
    Options,
    Quit,
    End
};
struct Area {
    int x, y, w, h;
};
constexpr Area buttons[End] = {{},
                               {275, 10, 114, 34},
                               {395, 10, 36, 34},
                               {435, 10, 36, 34},
                               {24, 58, 436, 133},
                               {24, 206, 436, 66},
                               {24, 272, 436, 66},
                               {326, 351, 59, 32},
                               {385, 351, 59, 32},
                               {24, 395, 436, 55},
                               {267, 460, 59, 32},
                               {326, 460, 59, 32},
                               {385, 460, 59, 32},
                               {24, 502, 436, 62},
                               {16, 649, 148, 38},
                               {170, 649, 144, 38},
                               {366, 649, 98, 38}};

struct View {
    bool enabled = true, focus = false, smart = true, right = false, startup = false, hotkey = false;
    int count = 0, group = 0, motion = 0;
    DWORD hotkeyError = 0;
    bool together = false, edgeOnly = false, labels = false;
    bool systemMotion = true, preferStage = false, nativeMotion = true;
    Button hover = None, keyboard = None;
    HICON logo = nullptr;
};
void paintPanel(HWND hwnd, const View &v);
void paintCard(HWND hwnd, const std::array<HICON, 3> &icons, const std::wstring &title, int members,
               bool expanded, bool preview);
inline int scaled(int v, UINT dpi) { return MulDiv(v, (int)dpi, 96); }
