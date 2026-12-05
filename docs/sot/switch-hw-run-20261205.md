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
