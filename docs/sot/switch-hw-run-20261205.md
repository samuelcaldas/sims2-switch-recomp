# Console run 2026-12-05 (owner-pasted lines, not a collected folder)

Observed (verbatim from the owner, new NRO with diagnostics):
- `SVC_FAIL svcCreateCodeMemory result=0xce01`
- `SVC_FAIL map_pages errno=5 chunk=0x3DD4800000 live=10 budget=384 free=374`
- `SIMS2_SWITCH_WINDOW_BASE 0x3d33600000 span 0x100000000`
- `[void] mprotect commit A0000000+0120F000 failed: I/O error` (errno 5 = EIO, the provider errno now preserved)
- `host malloc 839 MB`, 7648 files mounted, 15 packs installed before the failure.

Derived (arithmetic and repo headers, not hardware-measured):
- `0xce01` = module 1 (Kernel), description 103. `reference/libnx/nx/include/switch/result.h` names 103 `KernelError_ResourceExhausted`.
- Failing chunk offset in the guest window = `0x3DD4800000 - 0x3d33600000 = 0xA1200000`, i.e. guest `A0000000 + 0x1200000`: the last chunk of the 0x0120F000-byte image (size 0xF000, not 2 MiB) if the first chunk is `A0000000`.
- `live=10` is the number of chunks already mapped successfully when the failure happened (`guest_mem_switch.c` increments on success). The pool budget (384, free 374) is not the limit.

Consequences:
- The earlier reading "the first commit failed" is wrong: 10 chunks (20 MiB) mapped; the failure came later.
- The applet-vs-title memory hypothesis is not supported by this run: free pool and host memory are not what failed; the kernel returned ResourceExhausted from svcCreateCodeMemory.

Open (two hypotheses that both fit, not decided): (A) the kernel has a small limit on live code-memory objects, about 10; (B) the failure is specific to the last partial chunk (size 0xF000). Launch mode (title or applet) was not recorded in the paste.
