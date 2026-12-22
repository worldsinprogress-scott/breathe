# Breathe

A quiet, offline breathing reminder for macOS, Windows and Linux. Free software under the [MIT license](LICENSE). No accounts, analytics, remote content or special permissions.

The sea-glass orb stays near the edge of your desktop. Hover for controls, click to start or dismiss a breath, drag to move, and scroll or pinch to resize. A secondary click opens the menu. Settings follow the system appearance.

![The floating controls](verification/light-hover.png) ![Guided breathing](verification/dark-hold.png)

## Use

Reminders default to 15 minutes. Under **Rhythm**, choose 2–60 minutes, optionally set active hours and enable login launch. Overnight ranges work. Equal endpoints mean all day. A reminder plays one chime and guides three 4-second inhales and 6-second exhales. Missed reminders never accumulate.

**Sound** previews River bowl, Hinoki bell and Dusk bronze. Silent mutes everything. **Orb** changes size and opacity. **Practice** selects Quick calm, Box, 4–7–8, Coherent or Physiological sigh. Guided durations round to complete cycles. Pausing reminders keeps manual practice available.

Open the app again to bring up Settings. Use Tab, Shift-Tab, Space and arrows. With Settings focused, use Ctrl+B for practice, Ctrl+P for pause, Ctrl+arrows to move, Escape to close and Ctrl+Q to quit. Use Command on macOS. On restricted Wayland desktops the compositor manages placement. Without a tray, the panel provides a menu and can be minimized.

## Install and remove

These are **unsigned test packages**. Verify the source and compare SHA-256 with the artifact log before opening. Local policy may prevent launch. Leave protections enabled and build from source if you prefer.

| Platform | First launch | Removal |
| --- | --- | --- |
| macOS 14+, Apple Silicon | Open the DMG, copy Breathe to Applications and eject. The app has a local ad-hoc signature without Apple notarization. If Gatekeeper blocks a trusted copy, try opening it once and use **System Settings → Privacy & Security → Open Anyway** if offered. | Quit and move the app to Trash. |
| Windows 11 x64 | Run the per-user installer. Expect an unknown publisher. If you trust the file and policy permits, choose **More info → Run anyway**. Start Breathe from the Start menu. | Use **Settings → Apps → Installed apps**. |
| Linux x86-64 | On Ubuntu 24.04, use `sudo apt install ./breathe-desktop_2.0.0_amd64.deb` or make the AppImage executable with `chmod +x Breathe-*.AppImage` and run it. The AppImage requires FUSE 2 or extraction via `--appimage-extract`. | Use `sudo apt remove breathe-desktop` or delete the AppImage. |

Disable Open at login before removal. Settings persist across upgrades. After quitting, the per-user Breathe folder can be removed to reset preferences. The app stores versioned JSON and an instance lock in `~/Library/Application Support/Breathe/`, `%LOCALAPPDATA%\Breathe`, or `$XDG_CONFIG_HOME/breathe/` (default `~/.config/breathe/`). Test profiles are isolated.

## Build from source

Start in the source root. Use CMake 3.24+ (CI pins 3.31.6), C++17 and Python 3.12 with Pillow 12.1.1 for visual tests. Use a virtual environment if needed. Network access is used only during toolchain setup and packaging. Assets are generated locally from C++ sources. CI generates them once on macOS and verifies their SHA-256 manifest on every runner.

### macOS

Install Xcode command line tools and CMake. Use a native Apple Silicon terminal.

```sh
python3 -m pip install Pillow==12.1.1
./build.command
open build/desktop/Breathe.app
```

The script configures a Release build and creates the DMG in `build/desktop`. Quit before running `./verify.command`. This rebuilds, opens disposable test windows, mounts the DMG read-only, checks reinstall behavior, exports a source archive and measures performance. Keep the display awake and leave the orb untouched for about ten minutes. Three reminder sounds will play.

### Windows

Use Visual Studio 2022 with Desktop development with C++, the x64 Native Tools environment, CMake and Python. Run these commands in PowerShell launched from that environment.

```powershell
python -m pip install Pillow==12.1.1 aqtinstall==3.3.0
python -m aqt install-qt windows desktop 6.8.3 win64_msvc2022_64 -O build/Qt -m qtmultimedia
$qt = "$pwd/build/Qt/6.8.3/msvc2022_64"
$env:Path = "$qt/bin;" + $env:Path
cmake -S . -B build/out -A x64 "-DCMAKE_PREFIX_PATH=$qt"
cmake --build build/out --config Release --parallel
ctest --test-dir build/out -C Release --output-on-failure
& .\build\out\Release\Breathe.exe
```

For the unsigned installer, install Inno Setup 6.5.4 and run `python packaging/package.py build/out $qt` in the same environment. The packaging script uses the Visual Studio app-local redistributable directory and Qt deployment tools.

### Linux

On Ubuntu 24.04 x86-64 install CMake, Python and the native dependencies listed in the setup script. Run from a graphical desktop.

```sh
bash packaging/linux-deps.sh
python3 -m pip install Pillow==12.1.1 aqtinstall==3.3.0
python3 -m aqt install-qt linux desktop 6.8.3 linux_gcc_64 -O build/Qt -m qtmultimedia
qt="$PWD/build/Qt/6.8.3/gcc_64"
cmake -S . -B build/out -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$qt"
cmake --build build/out --parallel
ctest --test-dir build/out --output-on-failure
build/out/Breathe
```

To build both Linux formats, download the pinned AppImageKit 13 tool. The script checks its digest before execution.

```sh
curl -fLsS https://github.com/AppImage/AppImageKit/releases/download/13/obsolete-appimagetool-x86_64.AppImage -o build/appimagetool
python3 packaging/package.py build/out "$qt" build/appimagetool
python3 tools/package_check.py build/out build/out/*.AppImage build/out/*.deb
```

## Verification and source layout

The shared timing, settings, procedural artwork and stereo instrument code lives in `src/`. AppKit and Core Animation provide the Mac host. Qt Quick and Qt Widgets share the Windows and Linux host. See [dependency notices](NOTICE.md).

CTest covers the core, scaled circular geometry, deadlines, media integrity, isolated relaunch, UI actions and 28 Light/Dark comparisons. The workflow collects results, PNGs, visual diffs, checksums and unsigned packages for review. It never publishes a release. Hosted tests cannot prove hardware performance, desktop input routing, sleep, display removal, actual audio, screen reader behavior or login registration. Check these on the installed app, including both X11 and Wayland.

For physical Windows and Linux measurements, set `BREATHE_TEST_ROOT` to a new absolute scratch directory and invoke the installed executable with `--verify --profile`. Keep the panel closed, audio enabled and Reduce Motion off for this specific motion test. The instrument reports one-core CPU, sampled resident memory and Qt frame swaps. Repeat on X11 and Wayland. Use a separate hands-on pass with reduced motion enabled.

Run `python3 tools/public_source.py build/Breathe-source.zip` to scan and export a source-only snapshot with the reference images and build scripts. Review the archive and dependency notices before sharing.
