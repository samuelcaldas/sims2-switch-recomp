# 0003 Switch M2 hardware gate

Status: **pre-registered, PENDING OWNER, spike, not playable**. Date: 2026-12-04. Local only.
Spec: [M2 spike design](../superpowers/specs/2026-12-04-switch-m2-spike-design.md). Facts:
[0002](0002-switch-m2-window-facts.md).

These pass criteria are written before any hardware run. No hardware run has been made. The agent
does not run the hardware gate: **The agent does not run the hardware gate.** Only the owner can, on
the owner's Switch. Until a result is recorded below, the M2 verdict is blocked and nothing here
claims gameplay, performance or compatibility.

## Pass criteria (the six GO criteria from the spec)

GO to M3 only if all hold:

1. Criterion 1: the hardware probe shows the chosen base is inside ASLR and Alias on the target
   firmware, or the owner approved fallback B or C in writing.
2. Criterion 2: host tests are green, including overflow, rollback and zero-fill.
3. Criterion 3: the real generated code compiles with devkitA64 GCC without changes to generated code,
   and the NRO links (veneer and relocation-overflow outcome recorded) with no undefined symbols
   outside the snapshot other than the host-runtime stubs.
4. Criterion 4: emulator gate, three identical runs and a 180 s soak, labelled EMULATOR-ONLY.
5. Criterion 5: the 1000-cycle leak check passes on the host, and the hardware cycle
   restores the pool count.
6. Criterion 6: the hardware run log, with its SHA-256, shows the window self-test marker
   `SIMS2_SWITCH_WINDOW_OK`.

NO-GO (stop M2, re-plan the memory design) if no base (A, B or C) can be placed in the Alias range on
the target firmware or the owner rejects C; if the GCC build needs generated-code changes; or if the
physical pages under the title budget (~3.2 GB minus ~120 MB code, INFERRED) cannot hold the working
set or the NRO cannot be loaded in title takeover mode. An emulator pass alone is never a GO.

## Base-address decision tree

Update (Task 15, 2026-12-04): the emulator probe showed `0x2000000000` outside the 36-bit space, so the
Switch build now picks the base at runtime (branch C, at the owner's Task 15 request; ADR 0002). The
gate run should therefore read `SIMS2_SWITCH_WINDOW_BASE` from the log instead of expecting
`0x2000000000`, and must additionally confirm that the loader hints `svcCreateCodeMemory` and
`svcControlCodeMemory` and that they succeed on the own process. The text below is the original
pre-registration and is kept as written.

`WINDOW_BASE` stays `0x2000000000` until the result is recorded below. A different base needs owner approval.
Branches B to D apply only after a recorded hardware probe result.

- **A. Keep `0x2000000000`.** Only if the probe shows it inside ASLR and Alias on the target firmware.
- **B. Different compile-time base.** Build with `-DVOID_GUEST_BASE=<value>`; no shared header edit.
  Owner approval is needed for the value.
- **C. Runtime base.** Shared-header change with per-access cost; needs written owner approval and an
  Android preprocessed-identity check. Not in the default path.
- **D. No window.** If nothing fits the Alias range, M2 is NO-GO.

## Run-log template

The owner returns one log per NRO run with these fields (all values come from the hardware, none from
an agent):

| Field | Meaning |
|---|---|
| `nro_sha256` | SHA-256 of the NRO, recorded before launch |
| `launch_path` | How it was launched, including which title was taken over |
| `applet_type` | Applet type reported at runtime |
| `aslr` | ASLR region bounds from the probe |
| `alias` | Alias region bounds from the probe |
| `system_resource_total` | `InfoType_SystemResourceSizeTotal` from the probe |
| `map_physical` | Result of one `svcMapPhysicalMemory` page at the candidate base (and `virtmemAddReservation` result, bookkeeping only, not placement evidence) |
| `window_marker` | Whether `SIMS2_SWITCH_WINDOW_OK <checksum>` was printed, last, with pool count restored |
| `committed_bytes` | Committed bytes at the end of the self-test, against the ~3.2 GB budget minus code size |

## Hardware run procedure (PENDING OWNER)

Status: **PENDING OWNER**. The agent does not guess any of these; the owner fills them in.

- Title takeover launch: the host title, the NPDM involved, and whether the Album R-launch path or
  another path is used. PENDING OWNER.
- SVC debug output capture on hardware (the channel behind `svcOutputDebugString`) so `PROBE`, marker
  and heartbeat lines can be returned. PENDING OWNER.
- Order of runs: probe NRO, then the self-test NRO. PENDING OWNER to confirm.
- SHA-256 of each NRO, recorded before launch. PENDING OWNER.
- Log files returned (one per run, with the fields above). PENDING OWNER.

## Result (PENDING OWNER)

Status: **PENDING OWNER**. No hardware run has been made. Nothing is recorded here until the owner
returns the logs; the verdict (GO, branch B/C, or NO-GO) is recorded here afterwards.
