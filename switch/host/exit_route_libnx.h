#ifndef SWITCH_HOST_EXIT_ROUTE_LIBNX_H
#define SWITCH_HOST_EXIT_ROUTE_LIBNX_H

/* Where the process goes when libnx leaves it (E19, console crash report 0x2A8, 2026-12-09, Instruction Abort 4 s
 * after a clean Sair). __libnx_exit jumps to envGetExitFuncPtr() after __appExit. For an NRO started by hbl that is
 * hbl's own return point: hbl takes the NRO's code away while the game's other threads (audio, render, timers,
 * guest threads) are still alive, and one of them faults. Called by userAppExit after the input pump stopped:
 * once the game has written its STOP marker the exit function becomes svcExitProcess, so the kernel ends every
 * thread together (Sair then lands on HOME, not on hbmenu). Before any STOP marker nothing changes and the
 * process still returns to the loader. Writes "SIMS2_SWITCH_EXIT route=svcExitProcess" to the log first. */
void exit_route_after_game(void);

#endif
