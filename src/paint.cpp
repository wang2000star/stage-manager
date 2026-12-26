#include "paint.h"
#include "language.h"
#include <objidl.h>
#include <gdiplus.h>
#include <cmath>
#include <algorithm>
using namespace Gdiplus;
#ifdef PANEPLUME_LAYOUT_TEST
#include <cstdio>
int layoutFailures = 0;
#endif
namespace {
using ui::pick;
using Ink = ARGB;
constexpr Ink paper = 0xfff5f6fb, white = 0xffffffff, ink = 0xff1b2137, muted = 0xff616982,
              accent = 0xff5651de;

void shape(GraphicsPath &p, RectF a, float r) {
    float d = r * 2;
    p.AddArc(a.X, a.Y, d, d, 180, 90);
    p.AddArc(a.GetRight() - d, a.Y, d, d, 270, 90);
    p.AddArc(a.GetRight() - d, a.GetBottom() - d, d, d, 0, 90);
    p.AddArc(a.X, a.GetBottom() - d, d, d, 90, 90);
    p.CloseFigure();
}

struct Canvas {
    Graphics &g;
    void box(float x, float y, float w, float h, float r, Ink fill, Ink stroke = 0) {
        GraphicsPath p;
        shape(p, {x, y, w, h}, r);
        SolidBrush b(fill);
        g.FillPath(&b, &p);
        if (stroke) {
            Pen pen(stroke);
            g.DrawPath(&pen, &p);
        }
    }
    void circle(float x, float y, float r, Ink c) {
        SolidBrush b(c);
        g.FillEllipse(&b, x - r, y - r, 2 * r, 2 * r);
    }
    void line(float x, float y, float l, float t, Ink c, float width = 1) {
        Pen p(c, width);
        p.SetLineCap(LineCapRound, LineCapRound, DashCapRound);
        g.DrawLine(&p, x, y, l, t);
    }
    void text(const wchar_t *s, float x, float y, float w, float h, float size, Ink c, bool bold = false,
              bool center = false) {
        Font f(pick(L"Microsoft YaHei UI", L"Segoe UI"), size, bold ? FontStyleBold : FontStyleRegular,
               UnitPixel);
        SolidBrush b(c);
        StringFormat fmt;
        fmt.SetAlignment(center ? StringAlignmentCenter : StringAlignmentNear);
        fmt.SetLineAlignment(StringAlignmentCenter);
        fmt.SetFormatFlags(StringFormatFlagsNoWrap);
        fmt.SetTrimming(StringTrimmingEllipsisCharacter);
#ifdef PANEPLUME_LAYOUT_TEST
        RectF bounds{};
        if (g.MeasureString(s, -1, &f, PointF{}, &fmt, &bounds) != Ok || bounds.Width > w + .5f ||
            bounds.Height > h + 1.0f) {
            if (layoutFailures < 20)
                std::wprintf(L"Text exceeds %.0f x %.0f at %.0f,%.0f (%.1f x %.1f) %ls\n", w, h, x, y,
                             bounds.Width, bounds.Height, s);
            layoutFailures++;
        }
#endif
        g.DrawString(s, -1, &f, RectF{x, y, w, h}, &fmt, &b);
    }
    void icon(HICON h, float x, float y, float size) {
        if (!h) return;
        PointF p[] = {{x, y}, {x + size, y + size}};
        g.TransformPoints(CoordinateSpaceDevice, CoordinateSpaceWorld, p, 2);
        int w = (int)std::lround(p[1].X - p[0].X);
        auto dc = g.GetHDC();
        DrawIconEx(dc, (int)std::lround(p[0].X), (int)std::lround(p[0].Y), h, w, w, 0, nullptr, DI_NORMAL);
        g.ReleaseHDC(dc);
    }
    void toggle(float x, float y, bool on, bool hero = false) {
        box(x, y, 40, 23, 11.5f, hero ? (on ? 0xff86ede5 : 0x55ffffff) : (on ? accent : 0xffc4c9d7));
        circle(x + (on ? 28.5f : 11.5f), y + 11.5f, 8.5f, hero && on ? 0xff253166 : white);
    }
    void landscape(const View &v) {
        auto state = g.Save();
        GraphicsPath clip;
        shape(clip, {24, 58, 436, 133}, 17);
        g.SetClip(&clip);
        LinearGradientBrush sky(Rect(24, 58, 436, 133), Color(0xff4d45c3), Color(0xfff6adac), 82.f);
        g.FillRectangle(&sky, 24, 58, 436, 133);
        circle(386, 120, 43, 0x16fff2d8);
        circle(386, 120, 32, 0x20fff2d8);
        circle(386, 120, 20, 0xffffe4bb);
        for (int i = 0; i < 32; i++)
            circle(219.f + (i * 83) % 244, 63.f + (i * 37) % 44, i % 4 ? 0.65f : 1.05f, 0xbaffffff);
        auto ridge = [&](Ink c, std::initializer_list<Point> ps) {
            SolidBrush b(c);
            g.FillPolygon(&b, ps.begin(), (int)ps.size());
        };
        ridge(0xff8b73d9, {{170, 190},
                           {210, 105},
                           {285, 129},
                           {316, 111},
                           {362, 142},
                           {386, 131},
                           {395, 133},
                           {458, 90},
                           {480, 193}});
        ridge(0xff5b55bb, {{145, 195},
                           {258, 112},
                           {284, 132},
                           {299, 124},
                           {343, 151},
                           {363, 145},
                           {378, 150},
                           {410, 126},
                           {424, 130},
                           {463, 102},
                           {463, 194}});
        ridge(0xff343777, {{115, 192},
                           {239, 123},
                           {329, 157},
                           {371, 167},
                           {394, 153},
                           {408, 151},
                           {433, 133},
                           {462, 126},
                           {462, 205}});
        ridge(
            0xff212658,
            {{122, 197}, {252, 144}, {336, 178}, {398, 166}, {432, 152}, {442, 152}, {461, 138}, {463, 198}});
        LinearGradientBrush veil(Rect(24, 58, 338, 133), Color(0xff212055), Color(0x00212055), 0.f);
        REAL f[] = {0, .13f, 1}, p[] = {0, .55f, 1};
        veil.SetBlend(f, p, 3);
        g.FillRectangle(&veil, 24, 58, 338, 133);
        // A tiny working desktop in the banner mirrors the configured edge.
        int x = v.right ? 420 : 261;
        for (int i = 0; i < 3; i++) {
            float y = 83.f + i * 28.f;
            box((float)x, y, 30, 21, 4, 0xce282851, 0x95ffffff);
            box(x + 3.f, y + 3, 24, 11, 2, i == 1 ? 0xff99e3df : i == 2 ? 0xfff4c2a6 : 0xffc9b8ff);
            line(x + 5.f, y + 17, x + 15.f, y + 17, 0x99ffffff, 1.5f);
        }
        g.Restore(state);
        text(pick(L"台前调度", L"Window groups"), 44, 73, 156, 36, ui::chinese ? 23.f : 19.f, white, true);
        toggle(ui::chinese ? 165.f : 204.f, 81, v.enabled, true);
        std::wstring label = ui::mode(v.enabled, v.focus);
        if (v.enabled) {
            label += L"   ·   " + std::to_wstring(v.count);
            label += pick(L" 个窗口", v.count == 1 ? L" window" : L" windows");
        }
        text(label.c_str(), 45, 111, 211, 25, 14, 0xffe8e9ff);
        const wchar_t *hint =
            !v.enabled                ? pick(L"点击此处重新启用", L"Click here to resume")
            : v.count < 2             ? pick(L"打开两个普通窗口即可切换", L"Open two windows to switch")
            : v.group == v.count      ? pick(L"所有窗口已在当前组", L"All windows are in one group")
            : !v.smart && !v.edgeOnly ? pick(L"单击侧栏预览即可切换", L"Click a preview to switch")
            : v.right ? pick(L"移到屏幕右边缘唤出侧栏", L"Move to the right edge for previews")
                      : pick(L"移到屏幕左边缘唤出侧栏", L"Move to the left edge for previews");
        text(hint, 45, 144, 216, 23, 12.5f, 0xffdce0ff);
    }
    void panel(const View &v) {
        g.Clear(paper);
        icon(v.logo, 24, 15, 25);
        text(ui::name(), 56, 9, 210, 36, 17, ink, true);
        if (v.hover == LanguageMenu) box(275, 10, 114, 34, 8, 0xffe7e9f3);
        Pen globe(muted, 1.2f);
        g.DrawEllipse(&globe, 285, 20, 14, 14);
        g.DrawEllipse(&globe, 289, 20, 6, 14);
        line(285, 27, 299, 27, muted, 1.1f);
        text(pick(L"简体中文", L"English"), 302, 10, 65, 34, 13, ink, false, true);
        line(371, 25, 375, 29, muted, 1.4f);
        line(375, 29, 379, 25, muted, 1.4f);
        if (v.hover == Close) box(435, 10, 36, 34, 8, 0xffe04b58);
        if (v.hover == Minimize) box(395, 10, 36, 34, 8, 0xffe7e9f3);
        line(407, 27, 419, 27, ink, 1.4f);
        Ink cross = v.hover == Close ? white : ink;
        line(448, 22, 458, 32, cross, 1.4f);
        line(458, 22, 448, 32, cross, 1.4f);
        landscape(v);
        box(24, 206, 436, 358, 16, white, 0xffe5e8f1);
        for (auto i : {Focus, Smart, Startup, PreferStage}) {
            if (v.hover == i) {
                auto a = buttons[i];
                box(28, a.y + 3.f, 428, a.h - 6.f, 12, 0xfff4f4ff);
            }
        }
        for (auto y : {272, 338, 395, 450, 502})
            line(80, (float)y, 440, (float)y, 0xffebedf4);
        for (auto y : {239, 305, 367, 422, 476, 533})
            box(41, y - 15.f, 30, 30, 9, 0xffeeedff);
        box(48, 233, 16, 12, 2, 0, accent);
        box(51, 235.5f, 10, 7, 1.5f, accent);
        box(48, 299, 16, 12, 2, 0, accent);
        line(53, 300, 53, 310, accent, 1.6f);
        line(57, 302, 60, 305, accent, 1.4f);
        line(60, 305, 57, 308, accent, 1.4f);
        box(48, 360, 6, 6, 1, accent);
        box(48, 368, 6, 6, 1, accent);
        box(56, 360, 8, 14, 1.5f, 0, accent);
        Pen power(accent, 1.7f);
        g.DrawArc(&power, 49, 415, 14, 14, -60, 300);
        line(56, 414, 56, 421, accent, 1.7f);
        text(ui::focus(), 80, 215, 225, 24, 15, ink, true);
        text(pick(L"切换时，自动最小化组外的普通窗口", L"Minimize windows outside the active group"), 80, 239,
             302, 22, 12.5f, muted);
        toggle(402, 228, v.focus);
        text(ui::smartHide(), 80, 281, 225, 24, 15, ink, true);
        text(v.edgeOnly
                 ? pick(L"仅靠边显示已启用，可在窗口选项里更改",
                        L"Edge only is on. Change it in Window options.")
                 : pick(L"窗口与侧栏重叠时，侧栏退到屏幕边缘", L"Hide previews when a window overlaps them"),
             80, 305, 312, 22, 12.5f, muted);
        toggle(402, 294, v.edgeOnly || v.smart);
        text(pick(L"侧栏位置", L"Preview strip"), 80, 350, 200, 33, 15, ink, true);
        box(326, 351, 118, 32, 9, 0xffeff0f6);
        box(v.right ? 385 : 328, 353, 57, 28, 7, white, 0xffe1e3ee);
        text(pick(L"左侧", L"Left"), 326, 351, 59, 32, 13, v.right ? muted : accent, !v.right, true);
        text(pick(L"右侧", L"Right"), 385, 351, 59, 32, 13, v.right ? accent : muted, v.right, true);
        text(pick(L"登录时启动", L"Start at sign-in"), 80, 406, 210, 32, 15, ink, true);
#ifdef PANEPLUME_STORE
        text(pick(L"在系统设置中管理  ›", L"Windows settings  ›"), 287, 406, 157, 32, 13, accent, false,
             true);
#else
        toggle(402, 411, v.startup);
#endif
        for (int i = 0; i < 3; i++) {
            float x = 49.f + 5 * i;
            line(x, 481.f - i * 2, x + 4, 474.f - i * 2, accent, 1.8f);
        }
        text(v.systemMotion ? pick(L"切换动画", L"Animation") : pick(L"系统已关闭动画", L"Motion is off"), 80,
             460, 180, 32, 15, ink, true);
        box(267, 460, 177, 32, 9, 0xffeff0f6);
        int mode = v.systemMotion ? v.motion : 2;
        box(269.f + 59 * mode, 462, 55, 28, 7, white, 0xffe1e3ee);
        const wchar_t *options[] = {pick(L"自然", L"Natural"), pick(L"轻快", L"Quick"),
                                    pick(L"关闭", L"Off")};
        for (int i = 0; i < 3; i++)
            text(options[i], 267.f + 59 * i, 460, 59, 32, ui::chinese ? 13.f : 12.5f,
                 i == mode ? accent : muted, i == mode, true);
        box(48, 527, 10, 8, 1.5f, 0, accent);
        box(53, 531, 11, 9, 1.5f, 0xffeeedff, accent);
        text(pick(L"窗翎动画优先", L"Prefer PanePlume animations"), 80, 508, 260, 25, 15, ink, true);
        const wchar_t *detail =
            !v.systemMotion || v.motion == 2
                ? pick(L"启用切换动画后生效", L"Turn on animations to use this option")
            : !v.nativeMotion ? pick(L"Windows 已关闭最小化动画", L"Windows minimize animations are off")
            : v.preferStage
                ? pick(L"切换后会重新启用该窗口的系统动画", L"Restores system animations after each switch")
                : pick(L"关闭时，最小化和还原交给 Windows", L"Use Windows animations when this is off");
        text(detail, 80, 533, 309, 23, 12.5f, muted);
        toggle(402, 521, v.preferStage);
        text(pick(L"切换到上一组", L"Previous group"), 25, 579, 170, 25, 13, muted);
        std::wstring status = pick(L"Ctrl  +  Alt  +  空格", L"Ctrl  +  Alt  +  Space");
        if (!v.hotkey) {
            if (!v.hotkeyError)
                status = pick(L"测试模式 · 未注册", L"Test mode · No shortcut");
            else if (v.hotkeyError == ERROR_HOTKEY_ALREADY_REGISTERED)
                status = pick(L"Ctrl + Alt + 空格 已被占用", L"Ctrl + Alt + Space is in use");
            else
                status =
                    pick(L"快捷键注册失败 (", L"Shortcut error (") + std::to_wstring(v.hotkeyError) + L")";
        }
        text(status.c_str(), 232, 579, 228, 25, 13, v.hotkey ? ink : muted, false, true);
        text(pick(L"把侧栏窗口加入当前组", L"Add a window to this group"), 25, 608, 212, 25, 13, muted);
        text(pick(L"向内拖动或 Shift + 单击", L"Drag inward or Shift-click"), 250, 608, 210, 25, 13, ink,
             false, true);
        line(24, 644, 460, 644, 0xffe0e3ef);
        std::wstring group = v.group > 1
                                 ? pick(L"解散当前组 (", L"Ungroup (") + std::to_wstring(v.group) + L")"
                                 : pick(L"当前未分组", L"No group");
        text(group.c_str(), 24, 650, 171, 36, 13, v.group > 1 ? accent : muted);
        auto optionsInk = v.hover == Options ? accent : muted;
        text(pick(L"窗口选项", L"Window options"), 162, 650, 144, 36, 13, optionsInk, false, true);
        float mark = ui::chinese ? 273.f : 291.f;
        line(mark - 3, 667, mark, 670, optionsInk, 1.3f);
        line(mark, 670, mark + 3, 667, optionsInk, 1.3f);
        text(ui::quit(), 356, 650, 110, 36, 13, v.hover == Quit ? accent : muted, false, true);
        if (v.keyboard != None) {
            auto a = buttons[v.keyboard];
            box(a.x + 1.f, a.y + 1.f, a.w - 2.f, a.h - 2.f, 8, 0, accent);
        }
    }
};

template <typename Draw> void render(HDC output, int width, int pixels, Draw draw) {
    Graphics g(output);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
    float d = (float)pixels / width;
    g.ScaleTransform(d, d);
    Canvas c{g};
    draw(c);
}
template <typename Draw> void paint(HWND hwnd, int width, Draw draw) {
    PAINTSTRUCT ps{};
    HDC dc = BeginPaint(hwnd, &ps);
    RECT r{};
    GetClientRect(hwnd, &r);
    if (r.right > 0 && r.bottom > 0) {
        HDC m = CreateCompatibleDC(dc);
        HBITMAP bmp = CreateCompatibleBitmap(dc, r.right, r.bottom);
        auto prev = SelectObject(m, bmp);
        render(m, width, r.right, draw);
        BitBlt(dc, 0, 0, r.right, r.bottom, m, 0, 0, SRCCOPY);
        SelectObject(m, prev);
        DeleteObject(bmp);
        DeleteDC(m);
    }
    EndPaint(hwnd, &ps);
}
} // namespace
#ifdef PANEPLUME_LAYOUT_TEST
void testPanel(HDC target, int width, const View &v) {
    render(target, panelWidth, width, [&](Canvas &c) { c.panel(v); });
}
#endif
void paintPanel(HWND hwnd, const View &v) {
    paint(hwnd, panelWidth, [&](Canvas &c) { c.panel(v); });
}
void paintCard(HWND hwnd, const std::array<HICON, 3> &icons, const std::wstring &title, int members,
               bool expanded, bool preview) {
    paint(hwnd, cardWidth, [&](Canvas &c) {
        c.g.Clear(expanded ? 0xff424066 : 0xff26283a);
        if (!preview) c.icon(icons[0], 60, 25, 38);
        int n = std::clamp(members, 1, 3);
        int width = expanded ? 154 : 10 + 26 * n + (members > 3 ? 26 : 0);
        float x = (cardWidth - width) * .5f;
        c.box(x, 82, (float)width, 30, 11, expanded ? 0xff313353 : 0xff222435, 0x6cffffff);
        if (expanded) {
            c.icon(icons[0], x + 5, 85, 24);
            c.text(title.c_str(), x + 32, 83, members > 1 ? 96 : 119, 27, 12, white);
            if (members > 1) {
                c.box(x + 129, 87, 21, 19, 7, 0xff645ee0);
                c.text(std::to_wstring(members).c_str(), x + 129, 87, 21, 19, 12, white, true, true);
            }
        } else {
            for (int i = 0; i < n; i++)
                c.icon(icons[i], x + 5 + 26 * i, 85, 24);
            if (members > 3)
                c.text((L"+" + std::to_wstring(members - 3)).c_str(), x + 81, 83, 30, 27, 11, white, true,
                       true);
        }
    });
}
