# PanePlume 0.4.1 validation

[简体中文](../验证记录.md)

Measurements from one Windows 11 x64 laptop at 150% display scaling, using an optimized clang-cl build. Times and memory vary with hardware, system load, window contents and display configuration.

## Desktop switching

The portable app ran with its test fixtures on the interactive desktop. All 47 checks passed, including live preview pixels, Shift-click and drag grouping, restoring maximized windows, keeping manually minimized windows minimized, and cleaning up interrupted transitions.

- All 60 alternating switches succeeded. The median time until foreground and minimize state were confirmed was 46.8 ms, the 95th percentile was 47.7 ms and the maximum was 48.5 ms. These measurements end before the animation necessarily finishes.
- Natural, Quick and Off produced 15, 10 and 0 callback samples in individual transitions. The longest Natural interval was 27.1 ms. Temporary DWM changes and resets both totaled 142, with zero reset errors. Denied writes fell back to Windows transitions.
- An independent check exercised 9,960 changes to pixel trajectories. For 600 intervals between frame clock callbacks, the median was 16.66 ms and the 95th percentile was 17.06 ms. The clock stopped sending callbacks when requests stopped. Actual screen presentation timing was not measured.
- With the strip hidden, the process used 17.90 MiB of working set and 3.57 MiB of private commit in a 2.5-second sample.

## Portable lifetime test

A separate non-interactive desktop held four persistent test windows. Each of 500 rounds created eight more windows, checked grouping and destroyed those eight windows. The test also changed the UI language and checked the title. No stale previews remained after closing the last window. The process exited normally.

| Measurement | Before churn | After 4,000 temporary windows | After 15 minutes idle |
| --- | ---: | ---: | ---: |
| Working set | 13.83 MiB | 14.98 MiB | 14.39 MiB |
| Private commit | 2.97 MiB | 4.38 MiB | 4.38 MiB |
| Handles | 134 | 134 | 134 |
| USER / GDI objects | 19 / 23 | 19 / 23 | 19 / 23 |

Private commit rose under load and had no net increase during the idle period. Windows reported no measurable increase in application CPU time over 900.22 seconds of idle sampling. These figures exclude the compositor and GPU, and the sandbox skips tray integration, hotkey registration and edge polling. The test cannot rule out long-term leaks.

## Localization and packaging

English and Simplified Chinese passed 96 layouts per edition at six scales from 100% to 250%. The MSIX was unpacked and checked against the Store binary. Each language has a separate product name and description. The manifest uses these resources for the shell and startup task. This test does not cover a Store-signed installation, sign-in startup or other monitors.
