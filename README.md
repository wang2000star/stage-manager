<img src="docs/icon.png" width="80" alt="PanePlume">

# PanePlume 0.4.1

**English** · [简体中文](README.zh-CN.md)

Switch between sets of windows on **Windows 11 x64** from a strip of live previews. Group your editor and browser, move to another task, then bring both back with one click. The interface supports English and Simplified Chinese.

[Download](https://wfz521.com/paneplume/) · [Releases](https://github.com/wang2000star/stage-manager/releases/latest) · [Privacy](PRIVACY.en.md) · [Issues](https://github.com/wang2000star/stage-manager/issues)

**Free for noncommercial use.** Commercial use, including internal business use, requires prior written permission or a valid commercial license. See [LICENSE](LICENSE).

<img src="docs/settings.en.png" width="355" alt="Settings showing focus mode, edge preferences and animation controls">

## Language

PanePlume follows your Windows language preference by default. Use the globe at the top of Settings to switch instantly between English and Simplified Chinese or return to **Use system language**. This changes the app interface and tray menus. Windows chooses the name shown in the Start menu independently.

## Quick start

1. Extract the portable ZIP, then open **PanePlume.exe** as a standard user. The portable binary is unsigned. Open two ordinary windows on your main display.
2. Move to the left edge to reveal previews. Click to switch, scroll for more, or press **Ctrl + Alt + Space** for the previous group.
3. Shift-click a preview or drag it inward to add that window to your current group. Right-click for individual windows. Open **Window options** for automatic grouping by app, edge-only mode and titles.
4. Enable **Focus mode** to minimize other ordinary windows. Pause or exit normally to let PanePlume restore windows it minimized. Esc hides settings. Click the tray icon to return. **Quit PanePlume** exits.

## Switching and grouping

For a two-window workspace, snap an editor and a browser side by side with **Win + Left / Right**. Shift-click the browser preview while the editor is active. Switch to a different task, then click the stacked preview to return. Grouping preserves window positions, so two maximized windows can still overlap.

| Action | Result |
| --- | --- |
| Right-click a preview | Pick a window within the group or ungroup it |
| **Keep visible in focus mode** on a single window | Keep a reference window visible across tasks for this session |
| **Window options** → **Group windows by app** | Group windows from the same executable while keeping manual groups |
| **Ctrl + Alt + Space** | Return to the previous group. Reopen Settings to retry if the shortcut was in use |
| **Esc** or **×** | Hide Settings. **Alt + F4** quits the app |

## Animations

For a window that folds toward the strip as another opens, try **Focus mode**, **Natural** and **Prefer PanePlume animations**. Use **Quick** for shorter transitions or **Off** to disable the extra movement. A new selection can interrupt a transition in progress.

Windows handles minimize and restore by default. The optional **Prefer PanePlume animations** setting temporarily disables transitions on participating windows and then re-enables them. Leave it off for apps that disable their own transitions. Force-quitting can interrupt cleanup. Reopen an affected window to reset it. Windows reduced motion disables extra animation. Remote Desktop sessions also skip the extra motion.

## Limits and preferences

Groups are session-only. Topmost windows, tools, owned dialogs, some fullscreen and elevated apps are excluded or may be inaccessible. Minimized previews may freeze and protected content may appear blank. Disable portable login startup before moving the executable. The Store build uses Windows startup settings.

## Build and test

Use PowerShell 7, Visual Studio 2022 with the Windows SDK, C++ tools and clang-cl. The icon is included. Regenerating it with `./tools/icon.ps1 -Refresh` requires Inkscape.

~~~powershell
./build.ps1 -CheckLanguages -CheckMotion
./build.ps1 -Test
~~~

Output is `build/PanePlume.exe`. `-CheckLanguages` renders both languages at six scales offscreen. `-CheckMotion` exercises the interpolator and frame clock without moving user windows. The separate `-Test` checks create and focus temporary windows on the interactive desktop and run an isolated instance that manages only test fixtures. Keep the desktop free during the run. If requested, activate Fixture 1. See [test results](docs/Validation.md) and [packaging instructions in Chinese](docs/Store.md).
