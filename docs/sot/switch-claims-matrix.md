# Switch Claims Matrix

> **Rule:** No `HARDWARE` claim may be marked `VERIFIED` until `docs/sot/switch-hardware-gate-results.md` records a real console run.

| afirmacao | escopo | status | evidencia | o que falta para subir de escopo |
| :--- | :--- | :--- | :--- | :--- |
| Primeiro present no emulador (`SIMS2_SWITCH_FIRST_PRESENT frame=1`) | EMULATOR-ONLY | VERIFIED | `docs/sot/switch.md`, `switch/runtime/switch_milestone.c` | Run em console real em `docs/sot/switch-hardware-gate-results.md` |
| Audio mixer (`switch/audio/mixer.c`) | HOST-TEST | VERIFIED | `tools/check_switch_all.py`, `switch/audio/mixer.c` | Integracao e run em console real (`HARDWARE`) |
| Pad mapper e touch recognizer | HOST-TEST | VERIFIED | `tools/check_switch_pad_mapper.py`, `tools/check_switch_touch_recognizer.py` | Integracao ao laco real e run em console (`HARDWARE`) |
| `sims2.ini` validado contra `launcher_prepare` | HOST-TEST | VERIFIED | `tools/check_switch_launcher.py`, `tools/check_switch_kit_vs_launcher.py` (`0c18ad4`) | Run em console real (`HARDWARE`) |
| Zip montado e indexado (`game.zmi` + `zipmount.c`) | HOST-TEST | VERIFIED | `tools/check_switch_zip_index.py`, `tools/check_switch_kit_vs_launcher.py` | Run em console real (`HARDWARE`) |
| NRO com icone 256x256 e metadata NACP (`ASET`) | HOST-TEST | VERIFIED | `tools/check_switch_nro_icon.py`, `c772503` | Verificacao visual no hbmenu em console real (`HARDWARE`) |
| Cache de objetos em worktrees (`prepare_worktree.py`) | HOST-TEST | VERIFIED | `tools/prepare_worktree.py`, `b52abdf` | N/A (ferramenta de host) |
| Fila de testes (`tools/tq.py`) | HOST-TEST | VERIFIED | `tools/check_tq.py`, `docs/sot/test-queue.md` | N/A (ferramenta de host) |
| Kit de staging para SD card (`package_switch_sdcard.py`) | HOST-TEST | VERIFIED | `tools/check_switch_hardware_kit.py`, `e1a8a9f` | Teste em SD card + console real (`HARDWARE`) |
| Guia de triagem de hardware (`switch-hardware-triage.md`) | HOST-TEST | VERIFIED | `tools/check_switch_hardware_triage.py`, `d946a47` | Preenchimento apos run em console real |
| Entrada (toque/pad/mouse/teclado) ligada ao laco real do jogo | HARDWARE | UNVERIFIED | Run do dono em 2026-12-06: nenhum controle funcionou na tela de selecao (E11); na run seguinte (`85d50ca`, NRO ainda sem a correcao do pad) o toque chegou ao jogo (8 eventos) e os Joy-Cons seguiram sem funcionar segundo o dono (diagnostico `SIMS2_SWITCH_INPUT pad ...` adicionado, ainda nao visto no console); a correcao esta na `main` (`a240372`, entrada em thread propria) e nao foi vista no console. `docs/sot/switch-hw-run-20261206.md`, `docs/adr/0008-switch-real-game-input-audio.md`, `docs/sot/switch.md` | Rodar de novo no console com a correcao do branch `input-thread` (entrada fora da thread do jogo); opcional: os 3 runs de emulador com `--zip` |
| Audio audivel no jogo real (Ryujinx usa backend Dummy) | EMULATOR-ONLY | UNVERIFIED | `docs/adr/0006-switch-audio-facts.md`, `docs/adr/0010-switch-emulator-audio.md`, `docs/sot/switch.md` | Testar em console real (`HARDWARE`) ou captura via `pulseaudio` null-sink |
| Conteudo do frame apresentado (sem captura de tela) | EMULATOR-ONLY | UNVERIFIED | `docs/sot/switch.md` | Captura de tela no emulador ou foto do console real |
| Teclado nativo `swkbd` concluindo (so `request` e Applet criado) | HOST-TEST | UNVERIFIED | `tools/check_switch_swkbd_compile.py`, `docs/sot/switch.md` | Testar fluxo completo de `swkbd` em console real |
| Limite real do `.text` acima de 128 MiB (guard -5 MiB, sondas so de link) | EMULATOR-ONLY | UNVERIFIED | `docs/adr/0007-switch-link-headroom.md`, `docs/sot/switch.md` | Medir carga e execucao em console real (`HARDWARE`) |
| Uso eficiente de todos os nucleos/threads do console (requisito, ADR 0011) | HARDWARE | UNVERIFIED | Inventario e regras em `docs/sot/switch-cpu-cores.md`; nada medido por nucleo. `docs/sot/switch-cpu-cores.md`, `docs/adr/0011-switch-use-all-cores.md` | Relogio de CPU por thread que funcione no console e runs com antes/depois |
| Jogabilidade e desempenho do jogo | HARDWARE | NOT RUN | `docs/sot/switch.md` | Spike M3; nao aplicavel ate haver port jogavel |
| Offset UTC 0 | HARDWARE | PENDING OWNER | `docs/sot/switch.md` | Definicao/confirmacao do dono |
| Proveniencia do binario Ryujinx | EMULATOR-ONLY | PENDING OWNER | `docs/sot/switch.md` | Validacao de proveniencia pelo dono |
| Checks do Android (NDK r27c) dentro da imagem | HOST-TEST | UNVERIFIED | `tools/run_android_verify.py`, `docs/adr/0009-android-verification-env.md` | Em `main` na imagem: zig_build, guest_mem_routing e platform_guards PASS; 3 checks Windows-only SKIPPED e identidade do NDK NOT RUN. Falta rodar os Windows-only e a compilacao ARM64 |
| Boot e renderizacao em console Nintendo Switch real | HARDWARE | UNVERIFIED | Observado pelo dono em 2026-12-06 ate a tela de selecao de vizinhanca (nao e jogabilidade); o veredito e do dono. `docs/sot/switch-hw-run-20261206.md` (logs e capturas locais em `tmp/switch-hw-logs/`), `docs/sot/switch-hardware-gate.md` | Veredito do dono; jogabilidade, desempenho e o que vem depois da selecao seguem NOT RUN |
| Log em arquivo no SD card (`sdmc:`) | HARDWARE | UNVERIFIED | `docs/sot/switch.md` (branch `switch-file-log` nao mesclada) | Mesclar `switch-file-log` e validar escrita em `sdmc:` no console |
| Log em arquivo (`sdmc:/switch/sims2/sims2-log.txt`) | `EMULATOR-ONLY` (`sims2-log.txt` `20261204-212931-f1fdd3` + `sims2-log.prev.txt` `20261204-223414-2cb239`; hardware `UNVERIFIED`) | `switch/launcher/file_log.c`, `startup_libnx.c`, `tools/check_switch_file_log.py` |
