#!/usr/bin/env python3
"""Host checks for switch/host: services (SHA-256, UUID, clock, POSIX files), HID mapping, view fit
and the input bridge. Pure C probes compiled with the system compiler; no libnx."""
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import switch_host_check as host  # noqa: E402

FORBIDDEN_IN_PURE = ("libnx.h", "switch.h", "jni.h", "android/")
PURE_SOURCES = ("sha256.c", "uuid_source.c", "file_system_posix.c", "recovery_environment.c",
                "platform_posix.c", "hid_snapshot.c", "view_fit.c", "input_bridge.c", "input_pump.c",
                "input_bridge_desktop.c", "desktop_feed.c", "input_session.c", "pad_trace.c", "trap_facts.c", "open_failures.c", "cursor_image.c", "cursor_registry.c", "cursor_visibility.c",
                "thread_profile.c", "thread_profile_sample.c", "thread_profile_report.c",
                "thread_profile_format.c", "mem_stress.c")
PURE_SOURCES += ("gfx_live.c",)
TOUCH_SOURCES = ["touch_back.c", "touch_capture.c", "touch_chord.c", "touch_clear.c", "touch_click.c",
                 "touch_controller.c", "touch_down.c", "touch_pair.c", "touch_pointer.c", "touch_query.c", "touch_recognizer.c",
                 "touch_scroll.c", "touch_single.c", "touch_timers.c", "touch_up.c", "input_frame.c"]


def main():
    host.forbid_text([host.HOST / name for name in PURE_SOURCES if (host.HOST / name).exists()], FORBIDDEN_IN_PURE)
    host.run_probe("host_services", "host_services_check.c",
                   ["file_system.c", "neighborhood_recovery.c", "neighborhood_move.c", "neighborhood_names.c",
                    "neighborhood_resolve.c"],
                   ["sha256.c", "uuid_source.c", "file_system_posix.c", "recovery_environment.c",
                    "platform_posix.c"])
    host.run_probe("desktop_input", "desktop_input_check.c", ["desktop_input.c", "desktop_keys.c"])
    host.run_probe("hid_snapshot", "hid_snapshot_check.c", ["input_frame.c"], ["hid_snapshot.c", "view_fit.c"])
    host.run_probe("input_bridge", "input_bridge_check.c", ["pad_mapper.c"] + TOUCH_SOURCES,
                   ["input_bridge.c", "view_fit.c"])
    host.run_probe("app_layer_scenarios", "app_layer_scenarios_check.c", ["pad_mapper.c"] + TOUCH_SOURCES,
                   ["input_bridge.c", "view_fit.c"], ["switch/app_probe/src/scenarios.c"])
    host.run_probe("desktop_session", "desktop_session_check.c",
                   ["desktop_input.c", "desktop_keys.c", "pad_mapper.c", "preferences.c", "file_system.c"] + TOUCH_SOURCES,
                   ["input_session.c", "input_bridge.c", "input_bridge_desktop.c", "desktop_feed.c",
                    "hid_snapshot.c", "view_fit.c"])
    host.run_probe("handheld_pad", "handheld_pad_check.c",
                   ["desktop_input.c", "desktop_keys.c", "pad_mapper.c", "preferences.c", "file_system.c"] + TOUCH_SOURCES,
                   ["input_session.c", "input_bridge.c", "input_bridge_desktop.c", "view_fit.c"])
    host.run_probe("pad_trace", "pad_trace_check.c", [], ["pad_trace.c"])
    host.run_probe("trap_facts", "trap_facts_check.c", [], ["trap_facts.c"])
    host.run_probe("open_failures", "open_failures_check.c", [], ["open_failures.c"])
    host.run_probe("rename_replace", "rename_replace_check.c", [], [])
    host.run_probe("cursor_image", "cursor_image_check.c", [], ["cursor_image.c"])
    host.run_probe("cursor_registry", "cursor_registry_check.c", [], ["cursor_registry.c", "cursor_image.c"])
    host.run_probe("cursor_visibility", "cursor_visibility_check.c", ["pad_mapper.c", "input_frame.c"], ["cursor_visibility.c"])
    host.run_probe("input_pump", "input_pump_check.c", [], ["input_pump.c"])
    host.run_probe("mem_stress", "mem_stress_check.c", [], ["mem_stress.c"])
    host.run_probe("gfx_presets", "gfx_presets_check.c", [], [],
                   ["switch/launcher/gfx_options.c", "switch/launcher/gfx_presets.c"])
    host.run_probe("gfx_live", "gfx_live_check.c", [], ["gfx_live.c"])
    host.run_probe("thread_profile", "thread_profile_check.c", [],
                   ["thread_profile.c", "thread_profile_sample.c", "thread_profile_report.c",
                    "thread_profile_format.c"])
    syntax_check_runtime_binding()
    require_build_wiring()
    require_e12_query_riid_observer()


def syntax_check_runtime_binding():
    """runtime_input_port_host.c must match the real runtime headers (android/host)."""
    root = host.ROOT
    result = subprocess.run(
        ["cc", "-std=gnu11", "-fsyntax-only", "-Wall", "-Wextra", "-Iswitch/host", "-Iswitch/app",
         "-Iandroid/host", "-Iandroid/runtime", "switch/host/runtime_input_port_host.c"],
        cwd=root, capture_output=True, text=True)
    if result.returncode != 0:
        sys.exit("runtime_input_port_host.c does not match the runtime headers:\n" + result.stderr)


DESKTOP_WIRING = (
    ("switch/Makefile", ("host/desktop_feed.c", "host/input_bridge_desktop.c")),
    ("switch/host/hid_libnx.c", ("hidInitializeMouse", "hidInitializeKeyboard", "hidGetMouseStates",
                                 "hidGetKeyboardStates", "hid_libnx_read_desktop")),
    ("switch/host/game_input.c", ("hid_libnx_read_desktop", "desktop_feed_tick(", "input_session_release_desktop(")),
)


def require_desktop_wiring():
    """The USB mouse and keyboard path is libnx-only code the host probes cannot run: pin its wiring."""
    for relative, words in DESKTOP_WIRING:
        text = (host.ROOT / relative).read_text(encoding="utf-8")
        absent = [word for word in words if word not in text]
        if absent:
            sys.exit("%s lacks the desktop input wiring: %s" % (relative, ", ".join(absent)))


EXIT_WIRING = (
    ("switch/host/game_input.h", ("void userAppExit(void);",)),
    ("switch/host/game_input.c", ("void userAppExit(void)", "atomic_exchange(&input_started, false)",
                                  "SIMS2_SWITCH_INPUT thread=stopped", "SIMS2_SWITCH_INPUT thread=abandoned",
                                  '#include "exit_route_libnx.h"')),
    ("switch/host/exit_route_libnx.h", ("void exit_route_after_game(void);",)),
    ("switch/host/exit_route_libnx.c", ("void exit_route_after_game(void)", '#include "switch_milestone.h"')),
    ("switch/Makefile", ("host/exit_route_libnx.c",)),
)
LIBNX_INIT = "reference/libnx/nx/source/runtime/init.c"
LIBNX_ENV_HEADER = "reference/libnx/nx/include/switch/runtime/env.h"


def function_body(text, signature, where):
    """The C function that starts at signature, up to its closing brace at column 0."""
    start = text.find(signature)
    if start < 0:
        sys.exit("%s has no %s" % (where, signature))
    return text[start:text.index("\n}\n", start)]


def require_in_order(body, markers, where):
    positions = [body.find(marker) for marker in markers]
    if -1 in positions or positions != sorted(positions):
        sys.exit("%s must do, in this order: %s" % (where, " -> ".join(markers)))


def require_exit_wiring():
    """E18 (console crash report 0x1159 when the player chose Sair): libnx closes the HID service in __appExit,
    so the input pump must be stopped by then whichever thread leaves the process. libnx calls userAppExit
    first; the stop is idempotent (main calls it too) and waits for the pump before it touches the session."""
    for relative, words in EXIT_WIRING:
        text = (host.ROOT / relative).read_text(encoding="utf-8")
        absent = [word for word in words if word not in text]
        if absent:
            sys.exit("%s lacks the exit wiring: %s" % (relative, ", ".join(absent)))
    source = (host.ROOT / "switch/host/game_input.c").read_text(encoding="utf-8")
    require_in_order(function_body(source, "void switch_game_input_stop(void)", "game_input.c"),
                     ("atomic_exchange(&input_started", "input_pump_stop(&input_pump)",
                      "input_session_release_desktop("), "switch_game_input_stop")
    exit_body = function_body(source, "void userAppExit(void)", "game_input.c")
    if "switch_game_input_stop();" not in exit_body:
        sys.exit("userAppExit must call switch_game_input_stop()")
    require_exit_route(exit_body, (host.ROOT / "switch/host/exit_route_libnx.c").read_text(encoding="utf-8"))
    libnx = host.ROOT / LIBNX_INIT
    if libnx.exists():
        init_text = libnx.read_text(encoding="utf-8")
        require_in_order(function_body(init_text, "void __attribute__((weak)) __appExit(void)", LIBNX_INIT),
                         ("userAppExit();", "hidExit();"), "libnx __appExit")
        require_in_order(function_body(init_text, "NX_NORETURN __libnx_exit(int rc)", LIBNX_INIT),
                         ("__appExit();", "envGetExitFuncPtr()"), "libnx __libnx_exit")
    env_header = host.ROOT / LIBNX_ENV_HEADER
    if env_header.exists() and "void envSetExitFuncPtr(LoaderReturnFn addr);" not in env_header.read_text(encoding="utf-8"):
        sys.exit("libnx no longer offers envSetExitFuncPtr, which the exit route needs")


def require_exit_route(exit_body, route_source):
    """E19 (console crash report 0x2A8, Instruction Abort, 4 s after a clean Sair in the E18 run): __libnx_exit hands
    control back to the homebrew loader (hbl) through envGetExitFuncPtr, hbl takes the NRO's code away while the
    game's other threads still run, and one of them faults. Once the game has stopped (a STOP marker was written)
    the exit function is svcExitProcess instead, so the kernel ends every thread together. libnx reads the pointer
    after __appExit, so setting it inside userAppExit works, after the pump stop (E18) and with a log marker."""
    require_in_order(exit_body, ("switch_game_input_stop();", "exit_route_after_game();"), "userAppExit")
    require_in_order(function_body(route_source, "void exit_route_after_game(void)", "exit_route_libnx.c"),
                     ("switch_milestone_stopped()", "SIMS2_SWITCH_EXIT route=svcExitProcess",
                      "envSetExitFuncPtr((LoaderReturnFn)&svcExitProcess)"), "exit_route_after_game")


def require_build_wiring():
    makefile = (host.ROOT / "switch/Makefile").read_text()
    app_mk = (host.ROOT / "switch/app.mk").read_text()
    if "include app.mk" not in makefile or "$(wildcard app/*.c)" not in app_mk:
        sys.exit("switch/Makefile must include app.mk, which must build switch/app")
    require_desktop_wiring()
    require_exit_wiring()


def require_e12_query_riid_observer():
    """The GetResource observer accepts and records every plausible QueryInterface RIID stack slot."""
    core = (host.ROOT / "android/host/core.c").read_text(encoding="utf-8")
    required = ("trap_facts_find_riid_stack_slot(", "riid-slot=esp+%u")
    absent = [word for word in required if word not in core]
    if absent:
        sys.exit("android/host/core.c lacks the E12 QueryInterface RIID slot observer: " + ", ".join(absent))


if __name__ == "__main__":
    main()
