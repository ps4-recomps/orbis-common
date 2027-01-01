# orbis-common

Shared cross-platform infrastructure for the `ps4-recomps` native PS4 recompilation family:
- [**ScholarRecomp**](https://github.com/ps4-recomps/ScholarRecomp) (*Dark Souls II: Scholar of the First Sin*, GPL-2.0-or-later)
- [**YharnamRecomp**](https://github.com/ps4-recomps/YharnamRecomp) (*Bloodborne*, GPL-3.0-or-later)
- [**CinderRecomp**](https://github.com/ps4-recomps/CinderRecomp) (*Dark Souls III*, GPL-3.0-or-later)

Licensed under **GPL-2.0-or-later** so both GPL-2.0+ and GPL-3.0+ projects can consume it directly as a git submodule (`third_party/orbis-common`). Contains **zero game code, firmware, or copyrighted assets**.

## Modules

| Directory | Target / Library | Purpose |
|---|---|---|
| `pal/` | `orbis_pal` (+ `orbis_pal_redzone`) | Win64 POSIX glue (`compat_win.{h,c}`), non-SEH Win64 `orbis_setjmp`/`orbis_longjmp` (with `bb_*`/`dcp_*` aliases), and load-time Zydis SysV leaf red-zone trampoline protector (`redzone.{h,c}`). Future home of macOS Apple Silicon Mach VM & signal PAL. |
| `vfs/` | `orbis_vfs` | OS-agnostic in-memory virtual file overlay (`runtime_vfs.{h,c}`) and FromSoftware big-endian zlib DCX + BND4 + 64-bit `PARAM` helpers (`from_dcx.{h,c}`) for zero-disk-mutation patching. |
| `pkg/` | `orbis_pkg` | Standalone PS4 fake PKG (`fPKG`) extractor (`dcp::Package`, supporting host paths and Android SAF file descriptors) with pluggable OpenSSL (`crypto_openssl.cpp`) or Windows CNG (`crypto_win.cpp`) backends. |
| `vonline/` | `orbis_vonline_crypto` | Self-contained RSA-2048 (CRT Montgomery + SHA-1 OAEP / X9.31) + AES-CWC-128 transport cryptography for local `127.0.0.1` Virtual Online servers (DS2 / DS3 FRPG2). |
| `android-ui/` | `org.ps4recomps.androidui` | Pure-SDK native Android UI shell shared across `ps4-recomps` ports: PlayStation `TouchControllerOverlay` + layout editor + opacity dialog, `NativeDrawerLayout`, `IniFile`, `SettingsDialogBuilder`, `VulkanDriverStore` (Turnip downloader/manager), and `SaveArchiveHelper`. |
| `tools/` | Scripts | Portable zero-game-code / zero-host-path leak scanner (`leak_scan.py`) and MSYS2 CLANG64 runtime DLL closure copier (`win_dll_closure.ps1`). |

## Building & Running Tests

```bash
cmake -S . -B build -G Ninja -DORBIS_COMMON_BUILD_TESTS=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

## Submodule Usage

```bash
git submodule add https://github.com/ps4-recomps/orbis-common.git third_party/orbis-common
```

Consume via CMake (`add_subdirectory(third_party/orbis-common)`) or by directly compiling the individual module `.c`/`.cpp` sources with the module `include/` paths.
