# Console run 2026-12-05 (owner-pasted lines, not a collected folder)

Observed (verbatim from the owner, new NRO with diagnostics):
- `SVC_FAIL svcCreateCodeMemory result=0xce01`
- `SVC_FAIL map_pages errno=5 chunk=0x3DD4800000 live=10 budget=384 free=374`
- `SIMS2_SWITCH_WINDOW_BASE 0x3d33600000 span 0x100000000`
- `[void] mprotect commit A0000000+0120F000 failed: I/O error` (errno 5 = EIO, the provider errno now preserved)
- `host malloc 839 MB`, 7648 files mounted, 15 packs installed before the failure.

Derived (arithmetic and repo headers, not hardware-measured):
- `0xce01` = module 1 (Kernel), description 103. `reference/libnx/nx/include/switch/result.h` names 103 `KernelError_ResourceExhausted`.
- Failing chunk offset in the guest window = `0x3DD4800000 - 0x3d33600000 = 0xA1200000`, i.e. guest `A0000000 + 0x1200000`: chunk index 9 (the 10th) of the 0x0120F000-byte image. By code reading (`guest_mem_switch.c` map_chunk always passes `SWITCH_CHUNK_BYTES`), every chunk request is 2 MiB, including this one; the earlier note that the last chunk is a 0xF000 partial request was wrong.
- With `live=10` at the failure and only 9 image chunks before index 9, one more chunk was already live from elsewhere (unidentified). So the failing call was the 11th live code-memory object.
- `live=10` is the number of chunks already mapped successfully when the failure happened (`guest_mem_switch.c` increments on success). The pool budget (384, free 374) is not the limit.

Consequences:
- The earlier reading "the first commit failed" is wrong: 10 chunks (20 MiB) mapped; the failure came later.
- The applet-vs-title memory hypothesis is not supported by this run: free pool and host memory are not what failed; the kernel returned ResourceExhausted from svcCreateCodeMemory.

Owner statement (2026-12-05, not measured by the NRO): the console run was done with no RAM limit (full-memory launch); the exact launch mode name was not given. This makes a low-RAM cause (applet limit) unlikely for this run, but the `SIMS2_SWITCH_MEM` line was not in the pasted lines, so the available memory is still unmeasured.

Open: hypothesis (A), the kernel limits live code-memory objects to about 10, fits all the data; hypothesis (B), a failure specific to a 0xF000 partial chunk, is contradicted by the code (all requests are 2 MiB). `cm_probe` on the console separates a count limit from other causes. Nothing here is measured beyond the pasted lines. Launch mode (title or applet) was not recorded in the paste.

Emulator comparison (EMULATOR-ONLY, `docs/adr/0004-switch-m3-host-runtime-facts.md:347-349`): the emulator runs reached `SIMS2_SWITCH_FIRST_PRESENT frame=1` with `SIMS2_SWITCH_BACKING live=19 peak=19` (19 chunks of 2 MiB). If hypothesis (A) is true (about 10 live objects on the console), the current design needs at least about twice that many objects just to reach the first frame. What the game needs after frame 1 is not measured.

## Emulador (somente emulador)

- **Rotulo:** nao representa o kernel real; no console o 11o objeto falhou com 0xce01.
- **Job (`tq emulator`):** `20261205-102259-973025` (Ryujinx, `[debug] cm_probe = true`, `marker_found = true`)
- **NRO SHA-256:** `b3a3d30cef646b9b4ec5fd3498c135f691776b6dacc24d622110a58e7d8d9238`

```text
SIMS2_CM_PROBE_2M count=32 result=0x0
SIMS2_CM_PROBE_MAP count=32 op=none result=0x0
SIMS2_CM_PROBE_20M size=0x1400000 result=0x0
SIMS2_CM_PROBE_64M size=0x4000000 result=0x0
SIMS2_CM_PROBE_PARTIAL op=svcControlCodeMemory size=0xf000 result=0x0
SIMS2_CM_PROBE_DONE
```

---

## Rodada 2 (console, NRO e50a878e)

Source: `tmp/switch-hw-logs/hw-run-20261205-104451/sims2-log.txt` (exact lines):

```text
SIMS2_SWITCH_ENV_SIGNAL serial=XAW*** len=14
SIMS2_SWITCH_BUILD sha=500d059 dirty=1 built=2026-12-05T10:36:20-03:00 kind=m3
SIMS2_SWITCH_ENV=emulator-or-blanked
SIMS2_SWITCH_MEM total=3343908864 used=3339763712 limit=0 cur=0
SIMS2_CM_PROBE_2M count=10 result=0xce01
SIMS2_CM_PROBE_MAP count=10 op=svcCreateCodeMemory result=0xce01
SIMS2_CM_PROBE_20M size=0x1400000 result=0x0
SIMS2_CM_PROBE_64M size=0x4000000 result=0x0
SIMS2_CM_PROBE_PARTIAL op=svcControlCodeMemory size=0xf000 result=0x0
SIMS2_CM_PROBE_DONE
```

### Interpretacao MEDIDA
- **Limite de 10 objetos `CodeMemory` vivos:** o kernel recusa o 11o objeto `CodeMemory` com `0xce01` (`KernelError_ResourceExhausted`) mesmo em create-only (`SIMS2_CM_PROBE_2M count=10 result=0xce01`) e tambem no fluxo com `MapOwner` (`SIMS2_CM_PROBE_MAP count=10 op=svcCreateCodeMemory result=0xce01`). Hipotese (A) confirmada.
- **Objetos unicos maiores criam:** `20 MiB` (`SIMS2_CM_PROBE_20M size=0x1400000 result=0x0`) e `64 MiB` (`SIMS2_CM_PROBE_64M size=0x4000000 result=0x0`) criaram com `result=0x0`.
- **Chunk parcial `0xF000` cria/mapeia:** `SIMS2_CM_PROBE_PARTIAL op=svcControlCodeMemory size=0xf000 result=0x0` teve sucesso.
- **Memoria total reportada:** `SIMS2_SWITCH_MEM total=3343908864` B (`3.11 GiB`), `used=3339763712` B, `limit=0`, `cur=0`.

### Nao medido nesta rodada
- **`MapOwner` de objeto grande:** `SIMS2_CM_PROBE_20M` e `SIMS2_CM_PROBE_64M` testaram apenas criacao (`svcCreateCodeMemory`); `svcControlCodeMemory(MapOwner)` em objeto unico de `20 MiB` / `64 MiB` **nao esta medido**.
- **Modo de lancamento:** nao foi registrado no log (Title Takeover vs Applet Mode segue sem registro no log).
- **Serial `XAW*** len=14`:** classificado como `emulator-or-blanked` porque `switch/runtime/switch_build_id.c:27` trata `"XAW00000000000"` como `blank_prodinfo` (`SWITCH_ENV_EMULATOR`), mas o log mascara o restante (`XAW***`), entao nao da para distinguir pelo log se o serial e `XAW00000000000` ou um serial real `XAW...`.

---

## Rodada 3 (a preencher)

- **Status:** `PENDING OWNER` (NRO `5e3564b`, prefixo `debf8f22`)
- **Launch Mode:** `<Title Takeover / Applet Mode>`
- **Log (`sims2-log.txt` via `python3 tools/collect_hw_logs.py --sd <mounted_sd_root>`):**

```text
<colar linhas SIMS2_SWITCH_* e SIMS2_CM_PROBE_* / SIMS2_CM_PROBE_LARGE / SIMS2_CM_PROBE_64M_MULTI / SIMS2_CM_PROBE_R3_DONE>
```

### Tabela de interpretacao e decisao (por `stage` / `result`)

| Linha / Padrao | `stage` & `result` | Significado | Opcao que segue (`docs/sot/switch-codememory-options.md`) |
| :--- | :--- | :--- | :--- |
| `SIMS2_CM_PROBE_LARGE size=0x4000000` (`64 MiB`) | `stage=ok result=0x0` | `create + MapOwner + UnmapOwner` funcionam para 64 MiB | Habilita **Opcao (b)** (chunk global `64 MiB`) se `64M_MULTI` tambem passar |
| `SIMS2_CM_PROBE_LARGE size=0x8000000` (`128 MiB`) / `0x10000000` (`256 MiB`) | `stage=ok result=0x0` | Maior objeto unico com `MapOwner` OK = `128 MiB` / `256 MiB` | Permite chunk global ou regioes maiores (`64/128/256 MiB`) dentro do teto de 10 objetos |
| `SIMS2_CM_PROBE_LARGE size=0x...` | `stage=alloc` | Falha de `aligned_alloc` no heap host antes da SVC | Reduzir tamanho por objeto ou testar no modo com mais RAM disponivel |
| `SIMS2_CM_PROBE_LARGE size=0x...` | `stage=create result=0x<nonzero>` | `svcCreateCodeMemory` recusou esse tamanho | Usar o maior tamanho anterior com `stage=ok` |
| `SIMS2_CM_PROBE_LARGE size=0x...` | `stage=find result=0x0` | Sem janela ASLR/virtmem contigua para esse tamanho | Usar tamanho menor (`64 MiB` ou `20 MiB`) |
| `SIMS2_CM_PROBE_LARGE size=0x...` | `stage=map result=0x<nonzero>` | `svcControlCodeMemory(MapOwner)` falhou nesse tamanho | Se `64 MiB` falhar em `map` mas `20 MiB` mapear: seguir **Opcao (a)** (objeto grande so p/ EXE) ou investigar `MapOwner` |
| `SIMS2_CM_PROBE_LARGE size=0x...` | `stage=unmap result=0x<nonzero>` | `UnmapOwner` falhou apos mapear | Bloqueia reuso/decommit por chunk ate diagnosticar `UnmapOwner` |
| `SIMS2_CM_PROBE_64M_MULTI count=<n>` | `stage=ok result=0x0` (`n=10`) | 10 objetos de `64 MiB` (`640 MiB`) mapeados juntos OK | **Opcao (b)** com `SWITCH_CHUNK_BYTES = 64 MiB` viavel para todo o pool (ate `640 MiB` em 10 handles) |
| `SIMS2_CM_PROBE_64M_MULTI count=<n>` | `stage!=ok` (`n < 10`) | Teto simultaneo de `<n>` objetos de `64 MiB` (`<n> * 64 MiB` total) | Se `<n> * 64 MiB` cobrir o boot/jogo, **Opcao (b)** com teto `<n>`; senao testar chunk de `128/256 MiB` (se `LARGE` passou) ou **Opcao (a)** |
