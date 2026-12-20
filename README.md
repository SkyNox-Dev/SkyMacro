# SkyMacro

<img src="assets/SkyMacro.png" alt="SkyNox logo" width="96" />

**By SkyNox** · Version 0.9.0 · MIT License

SkyMacro is a native Windows desktop workspace for creating, managing and running local Lua automation profiles. Built with C++20, Win32 and the embedded Lua 5.5.1 runtime, it runs as a single executable without a separate Lua installation, account or network service.

## Project status

This is an independent, open-source hobby project originally developed for personal use and subsequently shared publicly. It is not presented as a finished product and makes no guarantee of completeness, reliability, or security. The software is provided as-is under the MIT License.

## Features

- Native English and Turkish interface with a dark editor, profile library and integrated Lua API reference.
- Create, clone, edit, validate, import and export UTF-8 Lua profiles.
- Save scripts and apply changes without restarting the application.
- Pause or resume execution from the workspace or notification area.
- Dedicated input capture and script execution threads.
- Live input, timing, output and runtime diagnostics.
- Local profile storage with atomic file replacement.

## Getting started

Launch `SkyMacro.exe` on Windows 10 or Windows 11 (x64). Choose or create a profile, edit its script, validate the Lua syntax and select **Save + Run** to apply it.

| Shortcut | Action |
| --- | --- |
| Ctrl+S | Save |
| Ctrl+Enter / F5 | Save and run |

The window's close button hides the workspace in the notification area. The engine continues running until paused or the application is terminated.

Profiles are stored in `%LOCALAPPDATA%\SkyMacro\Profiles\` as UTF-8 .lua files, with a maximum size of 1 MiB per profile. The Default profile is protected from deletion. Language preference is stored in the current user's Windows registry under `Software\SkyMacro`.

## Lua API

| Function | Purpose |
| --- | --- |
| `OnEvent(event, arg)` | Optional event callback for profile activation, primary-button transitions and Caps Lock changes. |
| `EnablePrimaryMouseButtonEvents(true)` | Compatibility function; primary-button event support is built in. |
| `IsKeyLockOn(name)` | Check Caps Lock, Num Lock or Scroll Lock state. |
| `IsMouseButtonPressed(n)` | Read mouse-button state (1–5). |
| `IsKeyPressed(vk)` | Read a Windows virtual-key state (1–254). |
| `MoveMouseRelative(x, y)` | Request relative pointer movement through Windows SendInput; returns the acceptance result. |
| `Sleep(ms)` | Cooperative timed wait (0–60000 ms). |
| `GetRunningTime()` | Windows uptime in milliseconds. |
| `SkyLog(text)` | Write a message to the activity log. |

The runtime supports standard Lua arithmetic, functions, tables, strings, math, UTF-8 and coroutines. Process and filesystem libraries and dynamic module loading are not exposed to profiles through `os`, `io`, `package`, `debug`, `dofile` or `loadfile`.

## Runtime and diagnostics

SkyMacro uses a dedicated Win32 Raw Input receiver, a separate Lua worker and a native desktop interface. Input capture, script timing and output measurements are displayed in the Diagnostics tab. These include input counts, buffered records, read errors, button-state disagreements, measured capture-to-output latency, scheduling overrun and Windows output results.

The application uses realtime process priority and time-critical worker scheduling. Startup requires Windows to accept its process and UI thread priority settings. Realtime scheduling can affect system responsiveness under sustained load.

The runtime uses standard Windows user-mode input APIs. There is no kernel driver, process injection or remote execution service.

## Build from source

Requirements: Visual Studio 2022 with the Desktop development with C++ workload, Windows SDK and CMake.

From the project root in PowerShell:

```powershell
.\scripts\build.ps1
```

The script configures an x64 Release build, runs the included CTest suite and produces `build\Release\SkyMacro.exe`.

Lua 5.5.1 and the MSVC runtime are statically linked. Lua's upstream source is included in `third_party/lua-5.5.1/`.

## Portable package

```powershell
.\scripts\package.ps1
```

The packaging script creates `dist\SkyMacro-0.9.0-win-x64.zip`, containing the executable, documentation, license notices and an executable SHA-256 checksum.

## Project structure

| Path | Contents |
| --- | --- |
| `src/` | Win32 UI, Lua runtime, input capture and profile storage |
| `assets/` | Application icon and artwork |
| `tests/` | Native unit and runtime tests |
| `scripts/` | Build, packaging and optional signing tools |
| `third_party/` | Embedded Lua source |

## Contributing

Contributions, improvements and bug reports are welcome. Contact: info@skynox.dev.

## License

SkyMacro's original source and documentation are licensed under the [MIT License](LICENSE). Lua retains its own MIT copyright and license, included in [THIRD-PARTY-NOTICES.txt](THIRD-PARTY-NOTICES.txt).
