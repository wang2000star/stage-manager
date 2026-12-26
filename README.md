<img src="docs/icon.png" width="80" alt="PanePlume">

# PanePlume · 窗翎

**English** · [简体中文](README.zh-CN.md)

Switch between sets of windows on **Windows 11 x64** from a strip of live previews. Group your editor and browser, move to another task, then bring both back with one click. The interface is in Simplified Chinese.

[Download](https://wfz521.com/paneplume/) · [Releases](https://github.com/wang2000star/stage-manager/releases/latest) · [Privacy](PRIVACY.en.md) · [Issues](https://github.com/wang2000star/stage-manager/issues)

**Free for noncommercial use.** Commercial use, including internal business use, requires prior written permission or a valid commercial license. See [LICENSE](LICENSE).

<img src="docs/settings.png" width="355" alt="Settings showing focus mode, edge preferences and animation controls">

## Quick start

1. Extract the portable ZIP, then open **PanePlume.exe** as a standard user. The portable binary is unsigned. Open two ordinary windows on your main display.
2. Move to the left edge to reveal previews. Click to switch, scroll for more, or press **Ctrl + Alt + Space** for the previous group.
3. Shift-click a preview or drag it inward to add that window to your current group. Right-click for individual windows. Open **窗口选项** for automatic grouping by app, edge-only mode and titles.
4. Enable **专注模式** to minimize other ordinary windows. Pause or exit normally to restore those minimized by PanePlume. Esc hides settings. Click the tray icon to return. **退出窗翎** exits.

## Limits and preferences

Windows handles minimize and restore by default. The optional **窗翎动画优先** setting temporarily disables transitions on participating windows and then re-enables them. Leave it off for apps that disable their own transitions. Force-quitting can interrupt cleanup. Reopen an affected window to reset it. Windows reduced motion disables extra animation.

Groups are session-only. Topmost windows, tools, owned dialogs, some fullscreen and elevated apps are excluded or may be inaccessible. Minimized previews may freeze and protected content may appear blank. Disable portable login startup before moving the executable. The Store build uses Windows startup settings.

## Build and test

Use PowerShell 7, Visual Studio 2022 with the Windows SDK, C++ tools and clang-cl. The icon is included. Regenerating it with `./tools/icon.ps1 -Refresh` requires Inkscape.

~~~powershell
./build.ps1
./build.ps1 -Test
~~~

Output is `build/PanePlume.exe`. Tests create and focus temporary windows on the interactive desktop and run an isolated instance that manages only test fixtures. Keep the desktop free during the run. If requested, activate Fixture 1. See [test notes](验证记录.md) and [packaging](docs/Store.md).
