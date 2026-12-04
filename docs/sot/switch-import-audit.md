# Switch Win32 Import and Boot-Path Audit

- **Status:** Active
- **Last verified:** 2026-12-04
- **Tool:** `tools/audit_imports.py` (`python3 -I` with `.venv` `pefile`)

## 1. PE Import Table (`Sims2EP9.exe` & `ijl15.dll`)

Counts below are verified against `android/host/*.c` `WINAPI_EXPORT` and `WINAPI_EXPORT_AS` registrations.

### `Sims2EP9.exe`

| DLL | Implemented | Total | Missing | Switch Classification |
| --- | ---: | ---: | ---: | --- |
| `ADVAPI32.dll` | 25 | 25 | 0 | Registry / settings (`registry.c`) |
| `AVIFIL32.dll` | 8 | 8 | 0 | Video / stubs |
| `DSOUND.dll` | 1 | 1 | 0 | Audio (`ord_1` -> `DirectSoundCreate8`) |
| `GDI32.dll` | 13 | 13 | 0 | Graphics / font / DC (`gdi32.c`) |
| `IMM32.dll` | 8 | 8 | 0 | Input / IME (`imm32.c`) |
| `KERNEL32.dll` | 210 | 213 | 3 | Core OS, memory, files, threading (`switch/compat`) |
| `MSVFW32.dll` | 8 | 8 | 0 | Video / stubs |
| `OLEAUT32.dll` | 3 | 3 | 0 | COM / OLE automation (ordinals) |
| `SHELL32.dll` | 4 | 4 | 0 | Filesystem / shell paths (`SHGetFolderPathA`, etc.) |
| `USER32.dll` | 84 | 85 | 1 | Windowing, input, timers, messages (`user32.c`) |
| `VERSION.dll` | 3 | 3 | 0 | Version info stubs |
| `WININET.dll` | 10 | 10 | 0 | Network stubs (offline) |
| `WINMM.dll` | 12 | 12 | 0 | Timers / audio (`timeGetTime`, `waveOut*`) |
| `WS2_32.dll` | 27 | 27 | 0 | Winsock (offline stubs in `sims2_shims.c`) |
| `d3d9.dll` | 0 | 1 | 1 | Graphics (`Direct3DCreate9` via `d3d9_*.c` / GLES) |
| `ole32.dll` | 9 | 9 | 0 | COM init (`CoInitialize`, etc.) |
| `steam_api.dll` | 0 | 8 | 8 | Steamworks (host-only / stubbed) |

### `ijl15.dll`

| DLL | Implemented | Total | Missing | Switch Classification |
| --- | ---: | ---: | ---: | --- |
| `KERNEL32.dll` | 57 | 57 | 0 | Core OS, memory, files |

## 2. Switch Classification Summary

- **Pure libc / host-emulated:** String, math, heap (`dlmalloc`), critical sections, TLS.
- **POSIX gaps (`switch/compat`):** `pread`, `mman` (`mmap`/`mprotect`), `pthread` wrappers, `stat`/`access`.
- **Android-guarded alternatives:** `AAudio` -> Switch audio backend; `ANativeWindow` / `EGL` -> Switch `nwindow` + `EGL`/`GLESv2`; `swkbd` for text input; `hid` for gamepad/touch.
- **Filesystem:** SDMC (`sdmc:/switch/sims2/`) mapped to Win32 paths (`TSData`, `Documents`).
- **Graphics:** `Direct3DCreate9` -> `d3d9_device.c` -> OpenGL ES (`EGL`/`GLESv2`).

## 3. Predicted Boot Path (from `0xA08248A3`)

- **Phase 1 — CRT & Process Init (VERIFIED in ADR 0004):** `GetStartupInfoA`, `GetCommandLineA`, `GetModuleHandleA`, `HeapCreate`, `TlsAlloc`, `InitializeCriticalSection`.
- **Phase 2 — Config & Registry (INFERRED):** Reads registry keys (`RegOpenKeyExA`, `RegQueryValueExA`) for install path, language, and graphics options.
- **Phase 3 — Window & D3D9/GLES Init (VERIFIED to first present in ADR 0004):** `RegisterClassA`, `CreateWindowExA`, `Direct3DCreate9`, `CreateDevice` -> `SIMS2_SWITCH_FIRST_PRESENT frame=1` (EMULATOR-ONLY).
- **Phase 4 — Main Menu & Audio/Input Loop (INFERRED):** `PeekMessageA`/`DispatchMessageA`, `GetTickCount`/`timeGetTime`, `DSOUND`/`WINMM` audio buffers, `TSData` package reads (`CreateFileA`, `ReadFile`).

## 4. Next Three Blockers & Proposed Tests

1. **Audio stream stability after first present (INFERRED):** Verify Switch audio backend does not underrun or stall the main loop (`check_switch_m3_audio` / emulator soak).
2. **Input event delivery in main menu (INFERRED):** Verify touch + HID pad events reach `USER32` message queue (`check_switch_input_frame.py` + scripted `input.txt` in emulator).
3. **Neighborhood / save write-back on SDMC (INFERRED):** Verify `CreateFileA`/`WriteFile` to `userdata` persists across cold restart (`check_switch_neighborhood_recovery.py`).
