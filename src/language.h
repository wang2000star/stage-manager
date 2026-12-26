#pragma once
#include <windows.h>
#include <cwchar>
#include <iterator>

// Only the UI thread reads and changes the language. Resolve Windows preferences
// at startup or when settings change, outside the animation loop.
namespace ui {
enum class Language : unsigned { System, English, Simplified };
inline Language preference = Language::System;
inline bool chinese = false;

constexpr Language decode(unsigned value) {
    return value == 1 ? Language::English : value == 2 ? Language::Simplified : Language::System;
}
inline Language match(const wchar_t *languages) {
    for (auto p = languages; *p; p += std::wcslen(p) + 1) {
        if (std::wcslen(p) < 2 || (p[2] != L'\0' && p[2] != L'-')) continue;
        if (_wcsnicmp(p, L"zh", 2) == 0) return Language::Simplified;
        if (_wcsnicmp(p, L"en", 2) == 0) return Language::English;
    }
    return Language::System;
}
inline bool systemChinese() {
    wchar_t names[512]{};
    ULONG count = 0, size = static_cast<ULONG>(std::size(names));
    if (GetUserPreferredUILanguages(MUI_LANGUAGE_NAME, &count, names, &size)) {
        auto selected = match(names);
        if (selected != Language::System) return selected == Language::Simplified;
    }
    return PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_CHINESE;
}
inline void use(Language value) {
    preference = value;
    chinese = value == Language::System ? systemChinese() : value == Language::Simplified;
}
inline const wchar_t *pick(const wchar_t *cn, const wchar_t *en) { return chinese ? cn : en; }
inline const wchar_t *name() { return pick(L"窗翎", L"PanePlume"); }
inline const wchar_t *focus() { return pick(L"专注模式", L"Focus mode"); }
inline const wchar_t *smartHide() { return pick(L"智能隐藏", L"Auto-hide"); }
inline const wchar_t *quit() { return pick(L"退出窗翎", L"Quit PanePlume"); }
inline const wchar_t *mode(bool enabled, bool focused) {
    if (!enabled) return pick(L"已暂停", L"Paused");
    return focused ? focus() : pick(L"自由切换", L"Free switching");
}
} // namespace ui
