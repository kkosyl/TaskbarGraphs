<div align="center">

<img src="app/app.ico" alt="TaskbarGraphs icon" width="64" height="64">

# TaskbarGraphs

**Live CPU and RAM graphs drawn right on the Windows taskbar, next to the system tray.**

A small native Win32/C++ app with no runtime dependencies.

[![Release](https://img.shields.io/github/v/release/kkosyl/TaskbarGraphs?include_prereleases&sort=semver)](https://github.com/kkosyl/TaskbarGraphs/releases)
[![Platform](https://img.shields.io/badge/platform-Windows%2010%20%7C%2011-0078D6?logo=windows)](#requirements)
[![Language](https://img.shields.io/badge/C%2B%2B-20-00599C?logo=cplusplus)](#building-from-source)
[![Build](https://img.shields.io/badge/build-CMake-064F8C?logo=cmake)](#building-from-source)
[![License: MIT](https://img.shields.io/badge/license-MIT-green.svg)](LICENSE)

![TaskbarGraphs on the taskbar](docs/screenshots/taskbar.png)

</div>

## Table of contents

- [About](#about)
- [Features](#features)
- [Screenshots](#screenshots)
- [Getting started](#getting-started)
  - [Download](#download)
  - [Requirements](#requirements)
  - [Building from source](#building-from-source)
  - [Running](#running)
- [Usage](#usage)
  - [Tray menu](#tray-menu)
  - [Command-line options](#command-line-options)
- [Configuration](#configuration)
  - [Settings file](#settings-file)
  - [Logging](#logging)
- [How it works](#how-it-works)
- [Project structure](#project-structure)
- [Troubleshooting](#troubleshooting)
- [Contributing](#contributing)
- [Acknowledgements](#acknowledgements)
- [License](#license)

## About

TaskbarGraphs puts a pair of compact, always-visible performance graphs on the taskbar, so you can see CPU load
and memory pressure at a glance without opening Task Manager. It sits next to the notification area, follows the
taskbar when its layout or DPI changes, and uses almost no resources itself.

> [!NOTE]
> TaskbarGraphs is in **pre-release** (0.x). It is in daily use but has not been tested widely yet, and settings may
> still change before 1.0. See the [changelog](CHANGELOG.md) for what is in each version.

## Features

- **CPU graph**: total processor time, from `GetSystemTimes` (or the `\Processor Information(_Total)\% Processor Time`
  PDH counter on machines with more than 64 logical processors).
- **RAM graph**: physical memory in use, overlaid with two paging series, **pages read/s** (`\Memory\Pages Input/sec`)
  and **pages written/s** (`\Memory\Pages Output/sec`). They are drawn as translucent areas over the RAM area,
  on a fixed scale of 0–10,000 pages/s (~40 MB/s), so light background paging stays a sliver near the bottom and
  heavier paging clamps at full height. Each has its own colour and on/off switch.
- **Side-by-side or stacked layout**, with an adjustable width for each graph and a gap between them.
- **Solid colours or a 4-step height gradient** for each graph, plus adjustable fill opacity and optional smoothed curves.
- **Optional labels** (`CPU 20%`, `RAM 44%`) with your choice of font size, colour and corner.
- **Configurable update interval and history length.**
- **Follows the taskbar**: the graphs reposition when the taskbar layout or DPI changes, and come back if Explorer restarts.
- **Pause when locked**, which stops sampling while the session is locked.
- **Start with Windows** (optional).
- **Dark-mode** Settings dialog and tray menu.
- **Single instance**: launching it again does not start a second copy.
- **Portable**: one statically linked `.exe`, no installer and no runtime to install.

## Screenshots

| Graphs close-up | Settings dialog |
| :---: | :---: |
| ![Close-up of the CPU and RAM graphs](docs/screenshots/graphs-zoom.png) | ![Settings dialog](docs/screenshots/settings.png) |

## Getting started

### Download

Download `TaskbarGraphs-<version>-x64.zip` from the [Releases page](https://github.com/kkosyl/TaskbarGraphs/releases),
extract it anywhere and run `TaskbarGraphs.exe`. It needs Windows 10 or 11 (x64) and nothing else.

The exe is not code-signed, so Windows SmartScreen may warn the first time you run it; choose **More info → Run
anyway** if you trust the download, or build it yourself as described below.

### Requirements

To build from source:

- Windows 10 or 11 (x64)
- Visual Studio 2022 with the *Desktop development with C++* workload, or the MSVC Build Tools
- CMake 3.25 or newer

### Building from source

```powershell
git clone https://github.com/kkosyl/TaskbarGraphs.git
cd TaskbarGraphs
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

The executable is written to `build\Release\TaskbarGraphs.exe`. It links the CRT statically, so you can copy it
anywhere and run it.

### Running the tests

The unit tests cover the history buffers, colour helpers, graph renderer, paging scale and settings file. They
are off by default; turning them on downloads [doctest](https://github.com/doctest/doctest) the first time you
configure (git and a network connection are needed once). To use a doctest checkout you already have, also pass
`-DFETCHCONTENT_SOURCE_DIR_DOCTEST=<path>`.

```powershell
cmake -S . -B build -DTASKBARGRAPHS_BUILD_TESTS=ON
cmake --build build --config Release --target TaskbarGraphsTests
ctest --test-dir build -C Release --output-on-failure
```

Each test case shows up as its own CTest test. Building only the `TaskbarGraphsTests` target leaves the app alone, so
this works while TaskbarGraphs is running. The tests never read or write your real `TaskbarGraphs.ini`; they use
scratch files in `%TEMP%`.

### Running

Start `TaskbarGraphs.exe`. The graphs appear on the taskbar next to the system tray, and a tray icon gives you access
to the menu. To have it start automatically, turn on **Start with Windows** in Settings.

## Usage

### Tray menu

Right-click the tray icon for:

| Item | What it does |
| --- | --- |
| **Settings…** | Opens the Settings dialog. **Apply** previews your changes live; **Cancel** reverts them. |
| **Pause / Resume** | Stops or restarts sampling. |
| **Stacked Layout** | Switches between side-by-side and stacked graphs. |
| **About** | Shows the version. |
| **Exit** | Closes the app. |

### Command-line options

| Option | Description |
| --- | --- |
| `--settings` | If TaskbarGraphs is already running, opens its Settings dialog. |
| `--startup` | Used by the *Start with Windows* registry entry. |

## Configuration

### Settings file

Settings are saved to `TaskbarGraphs.ini` next to the executable. If that folder is not writable, they go to
`%LOCALAPPDATA%\TaskbarGraphs\TaskbarGraphs.ini` instead.

Everything in the file can be changed from the Settings dialog, so you normally do not need to edit it by hand.

### Logging

A log file, `TaskbarGraphs.log`, is written next to the `.ini`. Its verbosity is set by `LogLevel` in the
`[Advanced]` section:

| Value | Level |
| :---: | --- |
| `0` | None |
| `1` | Error |
| `2` | Warn (default) |
| `3` | Info |
| `4` | Debug |

## How it works

- **Sampling**: CPU load comes from `GetSystemTimes` (PDH above 64 processors), paging rates from the Windows
  Performance Data Helper (PDH) API, and memory usage from `GlobalMemoryStatusEx`. Samples are kept in fixed-size
  ring buffers.
- **Drawing**: the graphs are rendered into a per-pixel-alpha layered window that sits over the taskbar.
- **Tracking**: the app watches the taskbar and tray position, DPI changes and Explorer restarts, and repositions the
  window to match.

## Project structure

```
app/                Win32 application: entry point, tray icon, taskbar tracking,
                    layered graph window, Settings dialog, dark mode, resources
src/core/           Metrics sampling (PDH / GlobalMemoryStatusEx), ring-buffer
                    history, paging scale, INI settings, theme, logging
src/render/         Area-graph renderer
tests/              Unit tests (doctest) for src/
docs/screenshots/   Images used in this README
.github/workflows/  CI build and release packaging
CMakeLists.txt      Build definition (the version number is set here)
CHANGELOG.md        Changes in each release
```

## Troubleshooting

- **The graphs don't appear.** Check that the app is running (look for the tray icon). If Explorer was restarted,
  give it a moment: the graphs come back automatically.
- **Settings don't stick.** The folder next to the executable may be read-only; look for the file in
  `%LOCALAPPDATA%\TaskbarGraphs\` instead.
- **Something else is wrong.** Set `LogLevel=4` in the `[Advanced]` section of the `.ini`, restart the app and check
  `TaskbarGraphs.log`. Please attach it when you open an issue.

## Contributing

Contributions are welcome.

1. Fork the repository and create a branch for your change: `feat/<short_description>` for a new feature,
   `bug/<short_description>` for a bug fix.
2. Build and test it locally on Windows 10 or 11.
3. Keep the code in the existing style (C++20, Win32 API, no extra runtime dependencies).
4. Open a pull request that describes what changed and why. Screenshots help for visual changes.
   GitHub then builds the app, runs the unit tests and posts the results as a comment on the pull
   request. Pull requests from forks show them on the workflow run page instead.
   The *Build and test* check has to pass before the pull request can be merged.

For bugs or feature ideas, please [open an issue](https://github.com/kkosyl/TaskbarGraphs/issues/new/choose) first
and pick the *Bug report* or *Feature request* form.

### Releasing

1. Set the new version in the `project()` call in `CMakeLists.txt`, and move the `[Unreleased]` entries in
   [CHANGELOG.md](CHANGELOG.md) under a heading for that version.
2. Merge that change into `main` through a pull request; `main` does not accept direct pushes. Then update your local
   `main`, tag it `v<version>` and push the tag, for example `git tag v0.9.1` and `git push origin v0.9.1`.
3. The *Build* workflow builds and tests the tag, checks that it matches the version in `CMakeLists.txt`, and opens a
   **draft** GitHub release with `TaskbarGraphs-<version>-x64.zip`, its SHA-256 checksum and the changelog notes.
   0.x versions are marked as pre-releases. Review the draft and press **Publish release**.

## Acknowledgements

TaskbarGraphs was inspired by the original **PerfGraph**, which used to be available from
[codefromthe70s.org](http://www.codefromthe70s.org/). This project is an independent reimplementation for current
versions of Windows; it shares no code with the original.

## License

Distributed under the MIT License. See [LICENSE](LICENSE) for details.
