# Switch NRO icon and title metadata Plan

> **For agentic workers:** use superpowers:subagent-driven-development or executing-plans, task by task. TDD: the check goes RED first.

**Goal:** The homebrew menu shows an icon, a title, an author and a version for `sims2_m3.nro` (owner request 2026-12-04).

**Architecture:** `switch/Makefile` already calls `elf2nro`. Add a NACP (`nacptool --create`) and pass `--icon` and `--nacp` so the NRO carries an asset section.

**Spec:** `docs/superpowers/specs/2026-12-03-nintendo-switch-port-design.md` (M0/M1 scaffolding, NOT playable).

## Global Constraints
- The icon is original or owner-supplied artwork. Never use The Sims artwork, game files or any third-party asset (publication allowlist, `THIRD_PARTY_NOTICES.md`).
- Icon: 256x256 baseline JPEG, committed under `switch/assets/icon.jpg` (add the `.gitignore` allowlist entry; verify with `git check-ignore -v`, never `git add -f`). The exact size limit accepted by hbmenu is UNVERIFIED.
- Title text says it is a spike, not a playable game. No claim about gameplay or hardware.
- The NRO itself is never committed.

### Task 1: Icon and NACP in the NRO
**Files:** Modify `switch/Makefile`; Create `switch/assets/icon.jpg`, `tools/check_switch_nro_icon.py`; Modify `docs/sot/switch.md`, `tools/check_switch_docs.py` if it lists files.
**Interfaces:** Produces `sims2_m3.nro` with an asset section (magic `ASET` after the NRO body) holding the icon and the NACP.
- [ ] Step 1: `check_switch_nro_icon.py` (host unit tests plus, when `build/switch/m3/sims2_m3.nro` exists, a parse of the NRO tail). RED: no `ASET` section, or no title string.
- [ ] Step 2: add `nacptool --create "The Sims 2 (Switch spike)" "<author from owner>" <version>` and `elf2nro ... --icon=switch/assets/icon.jpg --nacp=...` (rule in `switch/Makefile`, tools from devkitPro inside the Docker image).
- [ ] Step 3: rebuild through the queue (`build_nro`), GREEN; record the NRO SHA-256 before and after (the icon changes it).
- [ ] Step 4: run the emulator job once to prove the NRO still reaches `SIMS2_SWITCH_FIRST_PRESENT frame=1` (EMULATOR-ONLY).
- [ ] Step 5: document in `docs/sot/switch.md`; hbmenu rendering on a console is NOT RUN until the owner reports it.
**Owner input needed:** the artwork (or approval of a neutral generated placeholder) and the author name.
