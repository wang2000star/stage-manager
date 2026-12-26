// Run the settings renderer without reading or drawing on the user's desktop.
#include "../src/paint.h"
#include "../src/language.h"
#include <objidl.h>
#include <gdiplus.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>

extern int layoutFailures;
void testPanel(HDC target, int width, const View &v);

using ui::Language;
bool locales() {
    return ui::match(L"fr-FR\0en-GB\0zh-CN\0") == Language::English &&
           ui::match(L"zh-Hans-CN\0en-US\0") == Language::Simplified &&
           ui::match(L"ja-JP\0zh-CN\0") == Language::Simplified &&
           ui::match(L"ZH-sg\0") == Language::Simplified && ui::match(L"en\0") == Language::English &&
           ui::match(L"zh\0") == Language::Simplified && ui::match(L"eng\0de-DE\0") == Language::System &&
           ui::match(L"") == Language::System && ui::decode(0) == Language::System &&
           ui::decode(3) == Language::System && ui::decode(1) == Language::English &&
           ui::decode(2) == Language::Simplified;
}
int render() {
    CLSID png{};
    if (FAILED(CLSIDFromString(L"{557cf406-1a04-11d3-9a73-0000f81ef32e}", &png))) return 2;
    View current;
    current.hotkey = true;
    current.count = 4;
    current.group = 1;
    current.logo =
        (HICON)LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(101), IMAGE_ICON, 48, 48, LR_SHARED);
    if (!current.logo) return 3;
    int panels = 0;
    for (const auto choice : {Language::English, Language::Simplified}) {
        ui::use(choice);
        bool zh = choice == Language::Simplified;
        if (ui::chinese != zh || wcscmp(ui::name(), zh ? L"窗翎" : L"PanePlume")) return 4;
        for (int scale : {96, 120, 144, 168, 192, 240}) {
            int width = scaled(panelWidth, scale), height = scaled(panelHeight, scale);
            auto dc = CreateCompatibleDC(nullptr);
            BITMAPINFO info{};
            info.bmiHeader.biSize = sizeof(info.bmiHeader);
            info.bmiHeader.biWidth = width;
            info.bmiHeader.biHeight = -height;
            info.bmiHeader.biPlanes = 1;
            info.bmiHeader.biBitCount = 32;
            info.bmiHeader.biCompression = BI_RGB;
            void *bits = nullptr;
            HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
            if (!bitmap || !bits) return 5;
            auto old = SelectObject(dc, bitmap);
            for (int state = 0; state < 8; state++) {
                View sample = current;
                switch (state) {
                case 1:
                    sample.group = 2;
                    sample.focus = true;
                    sample.preferStage = true;
                    sample.right = true;
                    break;
                case 2:
                    sample.count = 1;
                    sample.motion = 1;
                    sample.smart = false;
                    sample.hotkey = false;
                    sample.hotkeyError = ERROR_HOTKEY_ALREADY_REGISTERED;
                    break;
                case 3:
                    sample.count = 0;
                    sample.systemMotion = false;
                    sample.edgeOnly = true;
                    sample.hotkey = false;
                    sample.hotkeyError = ERROR_ACCESS_DENIED;
                    break;
                case 4:
                    sample.enabled = false;
                    sample.hotkey = false;
                    sample.nativeMotion = false;
                    break;
                case 5:
                    sample.group = sample.count = 12;
                    sample.motion = 2;
                    break;
                case 6:
                    sample.group = 3;
                    sample.count = 100;
                    sample.smart = false;
                    sample.nativeMotion = false;
                    break;
                case 7:
                    sample.count = 8;
                    sample.edgeOnly = true;
                    sample.smart = false;
                    sample.focus = true;
                    sample.right = true;
                    sample.keyboard = LanguageMenu;
                    break;
                }
                testPanel(dc, width, sample);
                panels++;
                if (scale == 144 && state == 0) {
                    GdiFlush();
                    Gdiplus::Bitmap image(width, height, width * 4, PixelFormat32bppRGB, (BYTE *)bits);
#ifdef PANEPLUME_STORE
                    const auto path = zh ? L"build/store-settings.png" : L"build/store-settings.en.png";
#else
                    const auto path = zh ? L"build/settings.png" : L"build/settings.en.png";
#endif
                    if (image.Save(path, &png) != Gdiplus::Ok) return 6;
                }
            }
            SelectObject(dc, old);
            DeleteObject(bitmap);
            DeleteDC(dc);
        }
    }
    std::wprintf(L"%d settings layouts across two languages. %d size errors.\n", panels, layoutFailures);
    return layoutFailures ? 7 : 0;
}
int wmain() {
    if (!locales()) return 1;
    ULONG_PTR session = 0;
    Gdiplus::GdiplusStartupInput options;
    if (Gdiplus::GdiplusStartup(&session, &options, nullptr) != Gdiplus::Ok) return 8;
    int result = render();
    Gdiplus::GdiplusShutdown(session);
    return result;
}
