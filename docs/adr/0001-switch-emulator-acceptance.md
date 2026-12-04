# ADR 0001: Switch emulator acceptance

Date: 2026-12-03. Status: accepted (go, local only).

## Context
M0/M1 needs proof that `build/switch/sims2.nro` boots. The hello-world NRO prints
`SIMS2_SWITCH_BOOT_OK` to the libnx console (framebuffer only), so it cannot be read from
emulator stdout without OCR.

## What was tried (time-boxed spike)
- Eden (spec recon): not tried. No pinned, checksummed Linux build was available within the box.
- Ryujinx 1.3.31 (Avalonia binary `Ryujinx`; no `Ryujinx.Headless.SDL2` in this release) under
  Xvfb + Mesa llvmpipe, image `docker/switch/emulator/Dockerfile`.
  - Default memory manager (`HostMappedUnsafe`) crashed in the container (AccessViolation in
    `SetHeapSize`). Fixed with `--memory-manager-mode SoftwarePageTable`.
  - A read-only NRO mount failed (Ryujinx opens the file read-write); the runner copies the NRO
    into container `/tmp`.
  - `switch/src/main.c` now also calls `svcOutputDebugString(marker)`; Ryujinx logs it as
    `KernelSvc OutputDebugString: SIMS2_SWITCH_BOOT_OK`, which the runner matches on stdout.

## Result
`python3 tools/run_switch_emulator.py --nro build/switch/sims2.nro --keys <DIR> --timeout 120`
returned **exit 0** (marker seen about 2 s after load) on docker-dev. `--timeout 2` returned exit 3.
Keys dir used: an existing local directory holding the user's `prod.keys`, mounted read-only.
No firmware was installed; homebrew boots without it (Ryujinx warns that TimeZoneBinary is missing).

## Decision
Emulator acceptance is feasible locally. CI keeps gating on build + NRO validation
(`tools/check_switch_nro.py`) plus `tools/check_switch_emulator.py`; the emulator run is a local
acceptance step because it needs user-supplied keys.

Build the image:
`docker --context docker-dev build -t sims2-switch-emulator docker/switch/emulator`

## Security
- PROVENANCE: the Ryujinx binary is a **third-party build** (`ADEMOLA200/Ryujinx-Canary-Builds`,
  release 1.3.31); the original Ryujinx repository is no longer available. It is pinned by
  SHA256 `94c9352bd86bd6b7c24af8d440f7ecf62b672027efc3e71f3bd87bf13bd371cf` and the build fails on any
  download/checksum error, but the owner must vet this binary's provenance before trusting it.
- OWNER DECISION (2026-12-03/04): the owner approved using this pinned Ryujinx 1.3.31 binary for
  local acceptance runs. The approval covers exactly this version and SHA256; changing either needs
  a new decision recorded here. It does not extend to running the binary outside the container
  (`--network none`, non-root, read-only keys).
- Container: `--network none`, non-root user `emulator`, `no-new-privileges`, keys dir mounted
  read-only and symlinked (not copied); no keys/firmware in image or repo (`*.keys`, `firmware/`
  gitignored). The runner never reads or prints key contents.

## Unverified
- Exit 4 (emulator exits without marker) is implemented but was not reproduced end to end.
- Eden was not evaluated. Vulkan backend was not tried. Real hardware was not tested.
- Behaviour with installed firmware was not tested.
