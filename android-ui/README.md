# `orbis-common/android-ui` (`org.ps4recomps.androidui`)

Shared pure-Android-SDK native UI components (zero AndroidX/Gradle dependencies; compiles with plain `javac --release 11` + `d8`) for the `ps4-recomps` Android ports:

- **ScholarRecomp** (*Dark Souls II: SotFS*, `org.ps4recomps.scholarrecomp`) — consumes directly over `SDLActivity`.
- **CinderRecomp** (*Dark Souls III*, `org.ps4recomps.cinderrecomp`) — planned unified Android shell consumer.
- **YharnamRecomp** (*Bloodborne*, `org.ps4recomps.yharnamrecomp`) — keeps its upstream-aligned frontend; UX patterns here mirror its mobile ergonomics.

## Components

| Class | Role |
|---|---|
| `TouchPadSink` | Orbis `libScePad` button bitmask constants + virtual touch state callback interface (works with in-process JNI or out-of-process IPC). |
| `TouchControllerOverlay` | Translucent PlayStation dual-stick + shoulder/face/D-pad overlay, touch-anywhere anchored camera drag, per-aspect-ratio persistent layout profiles, drag + pinch + `-/+/Reset/Done` layout editor, configurable opacity. |
| `ControllerOpacityDialog` | Undimmed live opacity slider previewing `TouchControllerOverlay` over the running game (touch + gamepad A/B friendly). |
| `NativeDrawerLayout` | Left-sliding dark-charcoal + warm-gold drawer with scrim, section headers, live detail subtitles, pinned version/credits footer, and gamepad D-pad/A/B focus. |
| `IniFile` | Format-preserving, atomic `key = value` INI reader/writer (`ds2.ini`, `bbport.ini`, `ds3.ini`). |
| `SettingsDialogBuilder` | Reusable dark-themed native Android settings dialog builder (toggles, single-choice pickers, section headings, restart-needed tracking). |
| `VulkanDriverStore` | Adrenotools `.zip` / raw `.so` Vulkan driver store + built-in GitHub Releases Turnip downloader dialog with progress bar. |
| `SaveArchiveHelper` | PS4 `savedata/<user>/<CUSAxxxxx>` timestamped backup and atomic restore helper. |
| `ButtonRemapDialog` | Physical gamepad 16-button remapper persisted in `SharedPreferences` (`cross=circle,...`) with live apply and reset. |
| `TrophiesDialog` | Native Android PS4 Trophy browser rendering JSON trophy progress, grade badges, and unlock timestamps. |
| `AppUpdateDialog` | Reusable GitHub Releases latest-version checker and download launcher. |
| `LogReportHelper` | Bug-report zip exporter bundling recent logs, INI settings, `env.txt`, and device info (never saves or game assets). |

## CinderRecomp Integration Contract

When wiring **CinderRecomp** (or any future `ps4-recomps` title) to `orbis-common/android-ui`:

1. Add `third_party/orbis-common/android-ui/src/org/ps4recomps/androidui/*.java` to the APK `javac` source list.
2. Implement `TouchPadSink` in your main `Activity`:
   - **Single-process (`SDLActivity` + `libmain.so`):** forward `onTouchPadState(...)` to a ~25-line JNI hook in `runtime_pad.c` (`nativeSetTouchPadState`), plus `nativeSetDrawerOpen(boolean)` so opening the drawer neutralizes game input cleanly.
   - **Two-process (`BbPresent` + child runtime):** serialize the bitmask/axes into the runtime's atomic pad-state file.
3. Mount `TouchControllerOverlay` and `NativeDrawerLayout` into the root `FrameLayout` / `RelativeLayout` above the Vulkan surface and intercept `Back` / left-edge swipe to toggle the drawer.
4. Connect game-specific settings (Graphics, Virtual Online, Game options) via `SettingsDialogBuilder` + `IniFile`, calling a native `nativeReloadSettings()` hook (or restart) when saved.
