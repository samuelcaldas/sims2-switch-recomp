# Switch Claims Matrix

> **Rule:** No `HARDWARE` claim may be marked `VERIFIED` until `docs/sot/switch-hardware-gate-results.md` records a real console run.

| afirmacao | escopo | status | evidencia | o que falta para subir de escopo |
| :--- | :--- | :--- | :--- | :--- |
| Primeiro present no emulador (`SIMS2_SWITCH_FIRST_PRESENT frame=1`) | EMULATOR-ONLY | VERIFIED | `docs/sot/switch.md`, `switch/runtime/switch_milestone.c` | Run em console real em `docs/sot/switch-hardware-gate-results.md` |
| Audio mixer (`switch/audio/mixer.c`) | HOST-TEST | VERIFIED | `tools/check_switch_all.py`, `switch/audio/mixer.c` | Integracao e run em console real (`HARDWARE`) |
| Input scriptado (`input.txt`) | HOST-TEST | VERIFIED | `tools/check_switch_pad_mapper.py`, `tools/check_switch_touch_recognizer.py` | Run em console real (`HARDWARE`) |
| `sims2.ini` validado contra `launcher_prepare` | HOST-TEST | VERIFIED | `tools/check_switch_launcher.py`, `tools/check_switch_kit_vs_launcher.py` (`0c18ad4`) | Run em console real (`HARDWARE`) |
| Zip montado e indexado (`game.zmi` + `zipmount.c`) | HOST-TEST | VERIFIED | `tools/check_switch_zip_index.py`, `tools/check_switch_kit_vs_launcher.py` | Run em console real (`HARDWARE`) |
| NRO com icone 256x256 e metadata NACP (`ASET`) | HOST-TEST | VERIFIED | `tools/check_switch_nro_icon.py`, `c772503` | Verificacao visual no hbmenu em console real (`HARDWARE`) |
| Cache de objetos em worktrees (`prepare_worktree.py`) | HOST-TEST | VERIFIED | `tools/prepare_worktree.py`, `b52abdf` | N/A (ferramenta de host) |
| Fila de testes (`tools/tq.py`) | HOST-TEST | VERIFIED | `tools/check_tq.py`, `docs/sot/test-queue.md` | N/A (ferramenta de host) |
| Kit de staging para SD card (`package_switch_sdcard.py`) | HOST-TEST | VERIFIED | `tools/check_switch_hardware_kit.py`, `e1a8a9f` | Teste em SD card + console real (`HARDWARE`) |
| Guia de triagem de hardware (`switch-hardware-triage.md`) | HOST-TEST | VERIFIED | `tools/check_switch_hardware_triage.py`, `d946a47` | Preenchimento apos run em console real |
| Boot e renderizacao em console Nintendo Switch real | HARDWARE | PENDING OWNER | `docs/sot/switch-hardware-gate.md`, `docs/sot/switch-hardware-triage.md` | Resultado do dono em `docs/sot/switch-hardware-gate-results.md` |
| Log em arquivo no SD card (`sdmc:`) | HARDWARE | UNVERIFIED | `docs/sot/switch.md` | Implementacao/validacao de escrita em `sdmc:` no console |
