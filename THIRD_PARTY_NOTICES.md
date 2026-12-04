# Third-party notices

The port retains the existing notices in submodule source files and port patches and packages
component licenses in `assets/licenses` inside the APK. Dependency hashes and
origins are recorded in [dependencies.json](dependencies.json).

| Component | License / notice location |
| --- | --- |
| pcrecomp tools and runtime | MIT; `reference/pcrecomp/LICENSE`. The submodule plus `patches/pcrecomp.patch` preserves local lifter changes on base revision `904ac3129d0c9d05efbeec19a1dce6abbe7f5d26`. |
| MojoShader | Zlib; `reference/mojoshader/LICENSE.txt`. |
| glslang (Khronos Group) | BSD-3-Clause, with some files under other permissive licenses. Compiled from the pinned Android NDK's shaderc sources into `libsims2.so` for the native Vulkan renderer's run-time shader translations; the license headers of the compiled files are collected into the APK's `assets/licenses/glslang.txt`. |
| dlmalloc | MIT-0; notice at the beginning of `reference/dlmalloc/doc/dlalloc-2.8.6/malloc.c`. |
| ASTC encoder | Apache-2.0; `reference/astcenc/LICENSE.txt`. |
| etcpak | BSD-3-Clause; `reference/etcpak/LICENSE.txt`. Its bundled `bcdec.h` is MIT OR Unlicense. |
| FidelityFX FSR 1 | MIT; retained in `android/host/fsr1.h`. |
| XZ Embedded | 0BSD; `reference/xz-embedded/COPYING`, copied into the APK as `assets/licenses/xz-embedded.txt`. Compiled unmodified into `libs2xz.so`, which unpacks the xz-packed engine library on the first start of a build (`android/unpack/unpack.c`). |
| libnx (switchbrew) | ISC; `reference/libnx/LICENSE.md`, reproduced below. Pinned at v4.12.0; headers and reference only, the linked libnx comes from the Switch toolchain image. |
| Android NDK libc++ | Apache-2.0 WITH LLVM-exception; linked statically into `libsims2.so` (glslang is C++). The LLVM exception covers object code embedded this way. `libc++_shared.so` (the adrenotools libraries' runtime) is packaged with the NDK `NOTICE` as `assets/licenses/libcxx-ndk.txt`. |
| adrenotools and linkernsbypass | BSD-2-Clause; the pinned runtime licenses are copied into the APK (`assets/licenses/adrenotools.txt`, `linkernsbypass.txt`). They load the app-local Vulkan drivers of the native Vulkan renderer. |
| Mesa Turnip community binary | See the distribution limitation below and the APK's `assets/licenses/turnip-mesa.txt`. |
| Mesa PanVK (mali-panvk 58f2c55854 with the ports' patch; the shared reference `launcher/drivers/panvk`, SHA-256 `04bde80d…`) | Mesa MIT and the notices of the components compiled in: the reference's `NOTICE.txt`, copied into the APK as `assets/licenses/PanVK-NOTICE.txt`. Source, patch and recipe: `launcher/drivers/panvk/MANIFEST.json`. |

The bundled launcher is a source snapshot of the common launcher used by this
family of ports. Its source is retained in `android/launcher`; no separate
license grant is inferred for code without an explicit license notice.

### libnx (ISC)

Copyright 2017-2018 libnx Authors

Permission to use, copy, modify, and/or distribute this software for any purpose with or without fee is hereby granted, provided that the above copyright notice and this permission notice appear in all copies.

THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.

## Known distribution limitation

The pinned Mesa Turnip 26.0.0 R8 community asset does not contain a complete
component license manifest. The packaged `turnip-mesa.txt` records that
limitation; it is not a replacement for all applicable component licenses. A
complete notice manifest and the corresponding third-party runtime
sources/build instructions must be resolved before public binary distribution.

## Switch Build & Test Components

| Component | Version / Commit | License / Evidence | Role (Linked vs Build/Test-only) |
| --- | --- | --- | --- |
| devkitA64 / newlib / libstdc++ | `sims2-switch-toolchain` (exact `dkp-pacman -Qi` versions UNVERIFIED) | GPL-3.0-with-GCC-exception + newlib BSD/permissive (UNVERIFIED exact manifest) | Build toolchain & linked C/C++ runtime (`sims2_m3.nro`) |
| switch-mesa (`libEGL`, `libGLESv2`, `libglapi`) | `portlibs/switch` (UNVERIFIED version) | MIT and component permissive licenses (UNVERIFIED exact manifest) | Linked statically into `sims2_m3.nro` |
| `libdrm_nouveau` | `portlibs/switch` (UNVERIFIED version) | MIT (UNVERIFIED exact manifest) | Linked statically into `sims2_m3.nro` |
| `zlib` (`-lz`) | `portlibs/switch` (UNVERIFIED version) | Zlib (UNVERIFIED exact manifest) | Linked statically into `sims2_m3.nro` |
| Ryujinx | `1.3.31` (pinned SHA-256) | MIT (ADR 0001) | Test emulator only (never redistributed) |

## Game content & Non-redistributables

Original game files (`TSData`, `Sims2EP9.exe`, `ijl15.dll`), Switch keys/firmware, and the Ryujinx emulator binary are **not redistributable** and are excluded from this repository. Recompiled game code and resource overlays are derived from the original game; the licenses of the tools and runtime do not relicense that content. The project's own license/redistribution terms remain the owner's decision (not legal advice).
