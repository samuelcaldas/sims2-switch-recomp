# Escada de evidências: jogo no emulador Switch

Escopo: Ryujinx, **EMULATOR-ONLY**. Cada degrau abaixo descreve uma condição de aceitação proposta, não uma conquista. A evidência histórica em `docs/sot/switch.md:86` registra apenas `FIRST_PRESENT frame=1` em três execuções de `b526f5d` com ZIP montado; conteúdo do frame e progresso posterior não foram verificados. Isso não demonstra gameplay, desempenho ou compatibilidade no Switch físico; o port continua spike, não jogável.

## Preparação e identidade da execução

Registrar SHA completo, dirty, hash do NRO, versão/identidade do Ryujinx, configuração e tempo limite, IDs de jobs e resultado. `switch/runtime/switch_build_id.c:8` emite o SHA abreviado e dirty; a fila fornece a identidade da árvore e o hash do NRO. Confirmar ZIP do jogo e índice `game.zmi` disponíveis no SDMC; o runner valida `--zip` e índice em `tools/run_switch_emulator.py:115`, e `switch/m3/src/main.c:433` bloqueia reabertura malsucedida. O ZIP não estava montado nesta máquina segundo o relato do orquestrador; a montagem depende do dono. Usar somente os aliases da fila para dados e chaves, sem ler seu conteúdo. Ausência do ZIP, índice, marcador ou término antecipado é NOT RUN ou FAIL conforme o resultado da fila, nunca evidência de progresso.

## Marcadores que já existem

- `SIMS2_SWITCH_LAUNCHER_OK` após validação inicial (`switch/m3/src/main.c:428`); `BOOT_OK` no início da sequência M3 (`switch/m3/src/m3_boot.c:25`). Não provam execução do guest.
- `HOST_STAGE` e `GUEST_ENTRY` são emitidos por `switch/runtime/switch_milestone.c:66` e `:73`; os estágios e a entrada são chamados em `android/host/main.c:144` e `:247`. `IMPORT` é limitado a 64 entradas distintas (`switch/runtime/switch_milestone.c:29`, `:91`); `STOP` registra a primeira razão (`:103`).
- `FIRST_PRESENT frame=1` é uma única emissão (`switch/runtime/switch_milestone.c:124`) acionada por `switch/runtime/switch_platform.c:30`; não conta frames posteriores nem informa pixels. Heartbeat e `BACKING` vêm de `switch/m3/src/main.c:83`, e `PROGRESS` resume atividade de trace (`switch/runtime/switch_trace.c:64`); um heartbeat pode continuar mesmo com renderização parada.
- Input: `switch/host/game_input.c:103` abre o script quando habilitado; `:135` processa snapshots; `:127` limita a oito marcadores `INPUT_EVENT`, que contam chamadas de touch, não eventos consumidos pelo jogo. `INPUT_SCRIPT done` indica fim da leitura, não resposta do jogo (`:71`). A chamada ocorre no caminho de `d3d_present` (`android/host/d3d9_device.c:516`).
- `WINDOW_OK` em `switch/src/window_selftest.h:26` é checksum de um autoteste da janela, não hash do framebuffer do jogo. `INPUT_OK` em `switch/app_probe/input/main.c:104` pertence ao probe de input, não ao jogo.

## Degraus propostos

1. **Present repetido e estável.** Falta instrumentar o caminho de present com contador monotônico e timestamp, identificado pela execução, após conclusão verificável do present; hoje só há `FIRST_PRESENT`. Critério inicial: 120 presents consecutivos observados, `frame=1..120`, sem `STOP`, erro de renderer ou fim antecipado, com timestamps crescentes e intervalo total registrado. Usar `--soak` e coletar além do primeiro marcador (`tools/run_switch_emulator.py:200`, `:212`); o heartbeat sozinho não satisfaz o degrau. O limite de 120 é um alvo de teste, não exigência de FPS.
2. **Framebuffer com conteúdo.** Falta capturar pixels do framebuffer correto no estágio documentado antes/depois do swap e emitir por amostra `frame`, dimensões, formato, hash e contagem de pixels distintos/não pretos. Fixar resolução e formato, comparar com hash do framebuffer todo preto da mesma dimensão e verificar mais de uma cor na mesma imagem; hashes diferentes ao longo do tempo apenas mostram diferença e não identificam conteúdo. Critério: pelo menos duas amostras não pretas e não uniformes em frames diferentes, sem falhas de leitura. Calibrar orientação, alpha, cor e timing com fixture conhecida; hash isolado não prova que o jogo é visível nem que o conteúdo é correto.
3. **Menu identificável.** Falta um marcador de estado do jogo para menu pronto, com frame e identificador de estado de origem verificável, e uma captura correspondente. Critério: marcador `menu_ready` proposto mais imagem do mesmo frame identificada por inspeção humana ou comparação com referência validada para aquela versão e configuração; hash diferente não basta. Registrar fonte da referência e resultado. Não confundir o app probe/launcher com o menu do jogo.
4. **Bairro e lote carregados.** Faltam marcadores distintos propostos `neighborhood_ready` e `lot_ready`, com identificadores não sensíveis, frame e origem de estado validada. Critério: seleção reproduzível no menu, marcador de bairro seguido de marcador de lote, captura identificável de cada estado e continuidade de presents após cada um. Abrir arquivos, emitir heartbeat ou exibir tela de carregamento não prova conclusão. Utilizar dados de teste autorizados e registrar seu identificador sem incluir conteúdo privado no log.
5. **Input chega e altera o jogo.** Faltam ID correlacionado entre linha do script, chamada da ponte, evento consumido pelo guest e mudança observável do estado. Critério: script versionado injeta uma ação conhecida no menu ou lote, log mostra ID/frame da injeção e consumo no guest, seguido de estado esperado e captura correspondente; repetição controle sem ação não deve produzir a mesma transição no mesmo ponto. `INPUT_EVENT` e `INPUT_SCRIPT done` são evidência parcial da ponte, não de consumo ou efeito no jogo.

Para cada degrau, guardar resumo do job, hash do NRO e do fixture, trechos de marcadores estruturados, duração e capturas com sua origem. Falta de instrumentação ou ausência do ZIP impede avaliação dos degraus correspondentes. Não reinterpretar `marker found` como passagem dos degraus seguintes.

## Runbook da primeira observação após o ZIP ser montado

**Ainda não executado.** O dono deve disponibilizar o ZIP legível e configurar os aliases `sdmc.game` e `zip.game` na fila, junto com `keys.default`. O diretório `sdmc.game` deve conter os arquivos exigidos pelo runner, `game.zmi` correspondente ao ZIP e `sims2.ini` com `[game] data = zip` e `[debug] frame_stats = true`. Use os aliases configurados pelo dono; não coloque caminhos de chaves ou dados em relatos. A opção é desativada por padrão e as amostras GL ainda não foram verificadas no emulador.

Após compilar e ligar sequencialmente o NRO que será medido, anote seu SHA-256 e rode na raiz do checkout, substituindo `game` somente se os aliases tiverem outro nome:

```sh
python3 tools/tq.py status --line
python3 tools/tq.py submit emulator --worktree "$PWD" --arg nro=build/switch/m3/sims2_m3.nro --arg sdmc=game --arg zip=game --arg require_zip=1 --arg marker=SIMS2_SWITCH_FIRST_PRESENT --arg timeout=600 --arg hold_after_marker=120 --no-cache
python3 tools/tq.py wait <ID> --timeout 100
python3 tools/tq.py result <ID>
```

Repita `wait` quando retornar `wait-timeout`. Um `not_run` com `reason=zip-missing` indica que não houve execução: monte o arquivo e confira o alias. O `hold_after_marker` mantém a coleta por 120 segundos depois do primeiro present, sem a exigência de heartbeats do `soak`; saída antecipada é falha. O marcador procurado não estabelece, por si, progresso posterior.

No `summary.milestones`, leia `presents` (até 16 últimos marcos), `last_present` e `tag_counts.PRESENT` para os frames 2, 10, 30, 60, 120 e múltiplos de 300. `frame_stats` contém até as duas últimas linhas de `SIMS2_SWITCH_FRAME_STATS`: `w` e `h` são dimensões da janela; `nonblack` conta amostras com RGB não zero, `distinct` conta cores RGB distintas, e `hash` é FNV-1a de 64 bits sobre os bytes RGBA da amostra reduzida de até 64×36. `error=gl`, ausência da linha, ou fim antes do frame-alvo não confirma pixels. Esses números não identificam menu ou lote; compare a imagem capturada e o estado do jogo com referência validada antes de afirmar o degrau. Reporte verdict, exit_code, reason, git e hash do NRO; não há resultado novo neste runbook.

## Captura visual

- **Mecanismo no container (`docker/switch/emulator/Dockerfile`, `compose.yml`, `tools/run_switch_emulator.py`):** a imagem `sims2-switch-emulator` não instala `xwd`, `ffmpeg` nem `imagemagick`, mas o `Xvfb` nativo suporta `-fbdir <dir>` (mapeando o framebuffer em arquivo XWD `Xvfb_screen0` via `mmap`). Com `/sdcard-host` montado em `:rw` (`docker/switch/emulator/compose.yml:10`), `run_switch_emulator.py --screenshot <caminho>` inicia `Xvfb :99 -screen 0 1280x720x24 -fbdir /sdcard-host/.fb` e, ao encerrar o container, converte `Xvfb_screen0` para PNG no host via `convert`.
- **Onde guardar:** exclusivamente sob `.playwright-mcp/` (ignorado pelo Git em `.gitignore:2`), validado por `validate_screenshot` em `tools/run_switch_emulator.py`.
- **Como anexar ao `tq emulator` (`tools/tq_kinds.py`, `tools/tq_execute.py`):** passe `--arg screenshot=true` (e opcionalmente `--arg screenshot_frame=N`, ex.: `600`, que repassa `--screenshot-frame N` ao runner para capturar uma única vez assim que `SIMS2_SWITCH_PRESENT frame=N` for emitido e continuar até o término normal) ao `tq.py submit emulator`; o worker passa `--screenshot .playwright-mcp/emu-<job_id>.png` e preenche `summary.screenshot` e `summary.screenshot_bytes` no resultado JSON.
