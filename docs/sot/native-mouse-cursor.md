# Ponteiro de Mouse Nativo (Windows) e Adaptação na Codebase

Este documento descreve como o ponteiro de mouse nativo de *The Sims 2* (`Sims2EP9.exe`) funciona na camada de compatibilidade (`android/host/`) e como adaptá-lo na codebase atual (Android, Desktop e Nintendo Switch) seguindo **Spec-Driven Development (SDD)** e **TDD**.

---

## 1. Funcionamento Nativo no Jogo de Windows (`Sims2EP9.exe`)

### 1.1 Cursor do sistema operacional (`LoadCursorFromFileA` + `SetCursor`) — `VERIFIED`
- O jogo **usa o cursor do sistema operacional** via `LoadCursorFromFileA` + `SetCursor` (verificado no código *lifted* e no log do emulador: **106 arquivos `.cur`/`.ani` lidos do ZIP**).
- As entradas `textures\cursor_paint.tex` (`HUD_CURSOR`) e `textures\cursor_paint_with_limfa.tex` (`HUD_CURSOR_LYMPHA`) em `android/host/hud.c:16-17`, `android/host/hud.h:11-20` e `android/host/d3dx9.c:977` **não são** o mecanismo pelo qual *The Sims 2* desenha seu cursor principal: `hud.c` apenas rotula texturas de HUD/pincel para diagnóstico da camada touch.

### 1.2 APIs Win32 (`android/host/user32.c`) e Direct3D 9 (`android/host/d3d9_device.c`)
- **Criação e seleção de cursor (`user32.c:1190,1207-1208,1553-1559`):** `LoadImageA/W`, `CreateCursor`, `LoadCursorFromFileA`, `CreateIconIndirect`, `SetCursor` e `LoadCursorA/W` são stubs de handle opaco (`next_cursor++` a partir de `0x00070001u`, ou `0x00020001u`).
- **Visibilidade e consulta (`user32.c:1182-1187,1568-1578`):**
  - `ShowCursor(bShow)` apenas incrementa/decrementa `cursor_count`.
  - `GetCursorInfo` preenche `CURSOR_SHOWING` (`1`), handle `0x00020001u` e a posição atual de `void_input_cursor(&x, &y)`.
  - `WM_SETCURSOR` (`0x0020`, `user32.c:820`) retorna `1`.
- **Métodos D3D9 (`d3d9_device.c:449-451,1507`):** `SetCursorProperties`, `SetCursorPosition` e `ShowCursor` são no-op (`D3D_OK` / `0`).

### 1.3 Estado de posição e fluxo de eventos (`android/host/input.c`)
- `input.c:15,58-59,67-78` mantém `cursor_x` e `cursor_y` (inicializados em `640, 360`), clampados a `[0, screen_w - 1]` × `[0, screen_h - 1]`, expostos por `void_input_cursor` e `void_input_set_cursor`.
- **Movimento relativo (`void_input_mouse_move`, `input.c:304-321`):** soma `(dx, dy)`, clampa na tela e enfileira `WM_MOUSEMOVE` (`0x0200`) com `(cursor_y << 16) | cursor_x`.
- **Posicionamento absoluto sem delta (`void_input_mouse_warp`, `input.c:323-333`):** atualiza `cursor_x, cursor_y` e enfileira `WM_MOUSEMOVE` (`0x0200`) **sem** gerar evento de movimento no anel DirectInput (`dinput8.c:116-135`).
- **Botões e roda (`input.c:335-365`):** `void_input_mouse_button` e `void_input_mouse_wheel` usam a posição atual do cursor.
- **Win32 `GetCursorPos` / `SetCursorPos` (`user32.c:1153-1180`):** leem e atualizam `void_input_cursor` / `void_input_set_cursor`.

---

## 2. Adaptação para a Codebase Atual

### 2.1 Separação de coordenadas (Físicas vs. Lógicas)
- A janela física pode diferir da resolução lógica do jogo (ex.: no Switch, `switch/runtime/switch_platform.c:18-22` define `1280x720`, enquanto `s2r_fit` ajusta o backbuffer `800x600` ou `1280x720`).
- **Regra de adaptação:** entradas físicas (toque, analógico ou mouse) devem ser projetadas para o espaço lógico do jogo antes de chamar `void_input_mouse_warp` / `void_input_mouse_move`, mantendo `GetCursorPos` e `WM_MOUSEMOVE` consistentes com o que o jogo desenha.

### 2.2 Ponte no Nintendo Switch (`switch/host/runtime_input_port_host.c`)
- `runtime_input_port_host.c:19-24` já conecta a porta de input do Switch diretamente ao host:
  - `bound_cursor` -> `void_input_cursor`
  - `bound_move` -> `void_input_mouse_move`
  - `bound_warp` -> `void_input_mouse_warp`
  - `bound_button` -> `void_input_mouse_button`
  - `bound_wheel` -> `void_input_mouse_wheel`
- Como *The Sims 2* usa `LoadCursorFromFileA` + `SetCursor` (hoje stubs opacos em `android/host/user32.c:1190,1558`) em vez de desenhar o cursor no framebuffer D3D9, a exibição visual do ponteiro no Switch/touch requer um **overlay de cursor** (implementação na branch `cursor-overlay`), além de traduzir o deslocamento/toque para `bound_move` (delta) ou `bound_warp` (posição absoluta).

---

## 3. Contrato TDD para Futuras Adaptações
Qualquer alteração futura no caminho de cursor deve seguir **RED -> GREEN** com testes de host antes da implementação:
1. **Clamp de coordenadas:** testar `void_input_set_cursor(-10, 99999)` garantindo clamp em `[0, screen_w - 1]` × `[0, screen_h - 1]`.
2. **Warp vs. Move:** testar que `void_input_mouse_warp` atualiza `GetCursorPos` e enfileira `WM_MOUSEMOVE`, sem produzir delta em `void_input_mouse_snapshot`.
3. **Ponte Switch:** testar `runtime_input_port_host` com `bound_warp` / `bound_move` / `bound_button` refletindo em `void_input_cursor`.
