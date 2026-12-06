# ADR 0011: Use every application core and thread of the console, efficiently

- Status: accepted (owner requirement, 2026-12-06). Nothing in it is measured on the console yet.
- Context: the recompiled guest runs one thread at a time under a ticket "machine" lock (`android/host/threads.c`), so the
  console's three application cores (`APPLICATION_CORES = 3`, `switch/compat/compat_wrappers.c`) are only used through
  host threads: render, file write-back, input, optional GL linking. The first console runs that reached the neighbourhood
  screen showed the game thread waiting for the render thread for about 78% of a 36.8 ms frame, a 291 s start-up frame with
  almost no GL work, and an input path that blocked the game thread for 500 ms per query because it ran on the game thread.
- Decision: efficient use of all cores and threads is a standing requirement of the Switch port. Work that does not have to
  run with the machine lock is moved to another thread; a thread never waits for an answer only its own thread can give;
  a new thread is listed in the inventory in [switch-cpu-cores.md](../sot/switch-cpu-cores.md) in the same commit, with the
  measurement that justifies it.
- Consequences: changes that add or move threads need a before/after log line from the console (the owner's run is the
  verdict); claims stay UNVERIFIED until then; making the guest itself run on several cores is out of scope (it would break
  the register-file model).
- Alternatives not taken: a fixed core map (no measurement supports one; the cores are homogeneous), more guest-parallelism
  (breaks the model), leaving it to the scheduler with no rules (the input-thread bug shows the cost).
