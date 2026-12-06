#ifndef SWITCH_RUNTIME_SWITCH_THREAD_PROFILE_LIBNX_H
#define SWITCH_RUNTIME_SWITCH_THREAD_PROFILE_LIBNX_H

/* Per-thread core and CPU log (R1 of docs/sot/switch-cpu-cores.md); the pure part is switch/host/thread_profile.h.
 *
 * Off unless [debug] thread_profile = true (the launcher exports S2_THREAD_PROFILE=1): then every call below
 * does nothing and __wrap_pthread_create is a direct call of the real pthread_create.
 *
 * The link makes it work: switch/Makefile passes -Wl,--wrap=pthread_create (M3 link only), so every thread made
 * with pthread_create, also from libstdc++ and the Mesa libraries, takes a slot in a 64-entry table before it runs
 * and gives it back when its routine returns. libnx has no API to list the process's threads. Blind spot: a thread
 * made straight with threadCreate shows up only if it calls switch_thread_profile_register_self (the game thread
 * does); a routine that ends with pthread_exit keeps its slot until it is read once more and fails. */

/* Reads S2_THREAD_PROFILE. When it is "1", starts the table and registers the libnx main thread as "main". Call
 * once from the main thread, after launcher_apply_initial_settings and before any thread is created. */
void switch_thread_profile_start(void);

/* The calling thread takes a slot under name (a string that outlives the thread). Returns the slot for
 * switch_thread_profile_release, or -1 when the profile is off or the table is full. */
int switch_thread_profile_register_self(const char *name);

/* Gives a slot back (the thread is about to end). A -1 slot is ignored. */
void switch_thread_profile_release(int slot);

/* The next pthread created by the calling thread is called name instead of "t+0x<routine offset>#<n>". name must
 * outlive that call; NULL clears the hint. Another thread's pthread_create never takes it. */
void switch_thread_profile_name_next(const char *name);

/* Called often from one thread (the heartbeat): when a 2 s window has passed, hands each log line to emit_line.
 * The lines are only valid during the call. */
void switch_thread_profile_tick(void (*emit_line)(const char *line));

#endif
