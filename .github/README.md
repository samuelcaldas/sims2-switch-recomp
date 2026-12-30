# The Sims 2 for Nintendo Switch

An unofficial homebrew port of the PC version of **The Sims 2 Legacy Collection** to the Nintendo Switch. The original
x86 program is translated to C (static recompilation) and built for the console, with a Windows compatibility layer,
an OpenGL ES renderer, touch and Joy-Con controls. You need your own copy of the game.

> **Looking for the Android version?** This is a fork of
> [phys-winner/pc_decomp_ts2](https://github.com/phys-winner/pc_decomp_ts2), the original project, for Android.
> Its [readme](../readme.md) is kept here unchanged. The recompiler and most of the game runtime come from there.

## Status: experimental

- **It runs on the one console it was tested on.** The logs of December 2026 show play sessions inside a lot, the
  longest with about 61 active minutes, and a clean exit from the game's menu.
- **Expect trouble.** It is slow, the first start takes minutes, and it can crash: see the [known errors](../docs/sot/emulator-errors-todo.md).
  Back up your saves.
- **The current source has not run on a console yet.** It includes upstream 0.7-dev, merged on 2026-12-30; the runs
  above used earlier builds.
- Only the Legacy Collection is built. The Castaway, Pet and Life Stories editions of the Android project are not.
- There is no compiled download. Performance and compatibility on other consoles or firmware versions are not known.

Details: [state of the port](../docs/sot/switch.md), [roadmap](../docs/sot/switch-roadmap.md),
[what is proved and how](../docs/sot/switch-claims-matrix.md). Emulator results are marked EMULATOR-ONLY and are not console results.

## What you need

- A Nintendo Switch that can run homebrew (Atmosphère or a fork), started with full memory: open the homebrew menu over an
  installed game while holding R, not from the album.
- The Sims 2 Legacy Collection for PC, Steam build 18015495, with exactly these files:

| File | SHA-256 |
| --- | --- |
| `EP9/TSBin/Sims2EP9.exe` | `7b65c2e8cb3100368d3e10db422768d99ef07169a7cee3aa30e6908aefd0ea88` |
| `EP9/TSBin/ijl15.dll` | `41d37bfb0a39017497e0aa373dc01f71ac9c5046c75f7cd269bee52112a5f3a1` |

This repository has no game files, generated game code, keys or firmware, and never will. Do not share an NRO you build:
it contains code translated from the game.

## Build

On Linux with Python 3.13 or later, Git and Docker.

```sh
git clone --recurse-submodules https://github.com/samuelcaldas/sims2-switch-recomp.git
cd sims2-switch-recomp
python3 -m venv .venv && .venv/bin/pip install -r requirements.txt
.venv/bin/python tools/prepare_dependencies.py
docker build -t sims2-switch-toolchain docker/switch

cp port.example.json port.json
mkdir -p original
cp "<game>/EP9/TSBin/Sims2EP9.exe" "<game>/EP9/TSBin/ijl15.dll" original/

for f in ida switches; do git show a84a70a:research/ida/ijl15.$f.json > research/ida/ijl15.$f.json; done

export SIMS2_DOCKER_CONTEXT=default    # the scripts use a context named docker-dev otherwise
.venv/bin/python -X utf8 -B tools/lift_sims2.py --jobs 8
python3 tools/build_switch_generated.py --all --variant patched
python3 tools/build_switch_runtime.py --compile-only
python3 tools/build_switch_runtime.py --link
```

The result is `build/switch/m3/sims2_m3.nro`.

The two `git show` lines fetch analysis files that were removed from the current tree; `tools/prepare_research.py`
can also make them with IDA Pro ([how](../readme.md#local-analysis-files)). These are the steps of the development
machine; nobody has yet repeated them from a fresh clone.

## Install

Copy to the SD card:

| Path on the card | What |
| --- | --- |
| `/switch/sims2/sims2_m3.nro` | the build |
| `/switch/sims2/game/` | the folders of your game installation (`EP9`, `Base`, ...) |
| `/switch/sims2/sims2.ini` | settings; written with default values at the first start |

The game can also stay in one uncompressed ZIP; `tools/package_switch_sdcard.py --help` prepares that folder.
If the game does not start, read `/switch/sims2/sims2-status.txt` and `/switch/sims2/sims2-log.txt`.

## Controls

| Input | Action |
| --- | --- |
| Left stick, L3 held | move the pointer, move it slowly |
| A / X / B | click / right click / back |
| Right stick, R3 | turn and tilt the camera, centre it on the active Sim |
| D-pad | scroll lists; hold to move the camera |
| ZL / ZR | zoom |
| L / R | one floor down / up |
| Y | game speed: normal, fast, ultra |
| Minus / Plus | pause / game options |
| Touch screen | touch controls of the Android version |

Text fields open the console's keyboard. The [input map](../docs/sot/switch-java-port-map.md) has every rule.

## Development

```sh
python3 tools/check_switch_all.py    # every Switch check; the ones that need Docker say SKIPPED without it
python3 tools/check_switch_docs.py   # this page and the Switch documents
```

Start at the [documentation index](../docs/README.md). Slow jobs go through the [test queue](../docs/sot/test-queue.md).
`readme.md` in the root belongs to upstream and must stay identical to it; changes about the Switch go here.

## License and credits

Source code: [GPL-3.0-only](../LICENSE). Third-party code: [notices](../THIRD_PARTY_NOTICES.md).

The recompilation, the Windows runtime, the renderers and the touch controls are the work of
[phys-winner](https://github.com/phys-winner/pc_decomp_ts2) and contributors. This fork adds the Switch layer.

This is an independent project, not affiliated with or endorsed by Electronic Arts, Maxis, Valve or Nintendo. The Sims
and its content belong to their owners.
