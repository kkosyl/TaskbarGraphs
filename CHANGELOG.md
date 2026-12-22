# Changelog

All notable changes to TaskbarGraphs are listed here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and versions follow
[Semantic Versioning](https://semver.org/). Until 1.0.0, releases are pre-releases: settings and behaviour may
still change between versions.

## [Unreleased]

## [0.10.0] - 2026-12-22

### Added

- A colour swatch next to each colour code in the Settings dialog.

## [0.9.0] - 2026-12-20

First public pre-release. It works day to day on the machines it was developed on, but it has not been tested
widely yet, so please [report problems](https://github.com/kkosyl/TaskbarGraphs/issues) with the log attached
(see *Troubleshooting* in the README).

### Added

- Live CPU and RAM area graphs drawn on the Windows taskbar next to the notification area.
- CPU load from `GetSystemTimes`, with the PDH processor counter used on machines with more than 64 logical
  processors.
- Pages read/s and pages written/s drawn over the RAM graph on a fixed 0–10,000 pages/s scale, each with its own
  colour and on/off switch.
- Side-by-side or stacked layout, per-graph width, gap between graphs, solid or 4-step gradient fills, fill opacity
  and smoothed curves.
- Optional `CPU nn%` / `RAM nn%` labels with font size, colour and corner settings.
- Settings dialog with live Apply and Cancel, plus a tray menu with Pause/Resume, layout switch, About and Exit.
- Follows the taskbar across layout and DPI changes, and comes back after Explorer restarts.
- Pause when the session is locked, Start with Windows, single instance, and `--settings` to open Settings in the
  running copy.
- Dark-mode Settings dialog and tray menu.
- Settings in `TaskbarGraphs.ini` next to the exe, falling back to `%LOCALAPPDATA%\TaskbarGraphs\`, with an
  optional log file.
- Version information in the exe's file properties and the About box.
- Unit tests (doctest) for the history buffers, colour helpers, graph renderer, paging scale and settings file.

[Unreleased]: https://github.com/kkosyl/TaskbarGraphs/compare/v0.10.0...HEAD
[0.10.0]: https://github.com/kkosyl/TaskbarGraphs/compare/v0.9.0...v0.10.0
[0.9.0]: https://github.com/kkosyl/TaskbarGraphs/releases/tag/v0.9.0
