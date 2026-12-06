"""Host checks for the Switch IPC buffer guard (switch/runtime/switch_ipc_guard*.c).

The guard keeps guest-window (code memory, no IPC permission) addresses out of IPC buffers; see
docs/superpowers/specs/2026-12-06-fs-ipc-buffer-guard-design.md. Nothing here runs on Horizon.
"""
import json
import subprocess
import sys
import tempfile
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO / "tools"))
import build_switch_runtime as runtime_build  # noqa: E402

MAKEFILE = REPO / "switch" / "Makefile"
GLUE = REPO / "switch" / "runtime" / "switch_ipc_guard_libnx.c"
GLUE_HEADER = REPO / "switch" / "runtime" / "switch_ipc_guard_libnx.h"
M3_MAIN = REPO / "switch" / "m3" / "src" / "main.c"
SWEEP_SNAPSHOT = REPO / "switch" / "m3_compile_sweep.json"
NEW_SOURCES = ("switch/runtime/switch_ipc_guard.c", "switch/runtime/switch_ipc_guard_libnx.c")
WRAPPED = ("fsFileRead", "fsFileWrite", "svcSendSyncRequest")


def function_body(source, signature, label):
    """Text from the definition that starts with signature to its closing brace at column 0."""
    start = source.find(signature)
    if start < 0:
        sys.exit("FAIL: %s: no definition starting with %r" % (label, signature))
    return source[start:source.index("\n}\n", start)]


def check_link_flags():
    """The three --wrap flags sit in the M3 link block, next to --wrap=fatalThrow."""
    text = MAKEFILE.read_text(encoding="utf-8")
    anchor = text.index("-Wl,--wrap=fatalThrow")
    block = text[text.rindex("ifeq ($(M3_LINK),1)", 0, anchor):text.index("\nendif", anchor)]
    for name in WRAPPED:
        if "-Wl,--wrap=%s" % name not in block:
            sys.exit("FAIL: switch/Makefile M3 link does not pass -Wl,--wrap=%s" % name)


def check_glue_defines_every_wrapper():
    if not GLUE.is_file():
        sys.exit("FAIL: switch/runtime/switch_ipc_guard_libnx.c is missing")
    source = GLUE.read_text(encoding="utf-8")
    for name in WRAPPED:
        for symbol in ("__wrap_%s(" % name, "__real_%s(" % name):
            if symbol not in source:
                sys.exit("FAIL: switch_ipc_guard_libnx.c does not use %s" % symbol)
    for needle in ("hipcParseRequest(", "g_void_guest_base", "VOID_GUEST_SPAN",
                   "_Static_assert(IPC_GUARD_RESULT_INVALID_CURRENT_MEMORY == MAKERESULT(Module_Kernel, 106)",
                   "_Static_assert(IPC_GUARD_RESULT_BAD_ARGUMENT == MAKERESULT(Module_Libnx, LibnxError_BadInput)"):
        if needle not in source:
            sys.exit("FAIL: switch_ipc_guard_libnx.c lacks %r" % needle)


def check_bounce_is_serialised():
    """Two threads must never share the single bounce: every bounce use sits between lock and unlock."""
    source = GLUE.read_text(encoding="utf-8")
    for wrapper, transfer in (("Result __wrap_fsFileRead(", "ipc_guard_read("), ("Result __wrap_fsFileWrite(", "ipc_guard_write(")):
        body = function_body(source, wrapper, wrapper)
        order = [body.find(token) for token in ("mutexLock(", transfer, "mutexUnlock(")]
        if min(order) < 0 or order != sorted(order):
            sys.exit("FAIL: %s must call mutexLock, %s, mutexUnlock in that order" % (wrapper, transfer))


def check_net_refuses_before_sending():
    """The safety net answers with the kernel's verdict and never reaches __real_ for a window request."""
    body = function_body(GLUE.read_text(encoding="utf-8"), "Result __wrap_svcSendSyncRequest(", "svc wrapper")
    refuse = body.find("IPC_GUARD_RESULT_INVALID_CURRENT_MEMORY")
    send = body.find("__real_svcSendSyncRequest(")
    if refuse < 0 or send < 0 or refuse > send:
        sys.exit("FAIL: __wrap_svcSendSyncRequest must return IPC_GUARD_RESULT_INVALID_CURRENT_MEMORY before __real_")


def check_heartbeat_reports_the_guard():
    if not GLUE_HEADER.is_file() or "switch_ipc_guard_format(" not in GLUE_HEADER.read_text(encoding="utf-8"):
        sys.exit("FAIL: switch_ipc_guard_libnx.h must declare switch_ipc_guard_format")
    body = function_body(M3_MAIN.read_text(encoding="utf-8"), "static void heartbeat_with_backing(", "heartbeat")
    if "switch_ipc_guard_format(" not in body:
        sys.exit("FAIL: heartbeat_with_backing does not print the SIMS2_SWITCH_IPC_GUARD line")


def check_sweep_knows_the_new_sources():
    sources = {runtime_build.relative(path) for path in runtime_build.runtime_sources()}
    snapshot = json.loads(SWEEP_SNAPSHOT.read_text(encoding="utf-8"))
    for name in NEW_SOURCES:
        if name not in sources:
            sys.exit("FAIL: %s is not a runtime source" % name)
        if snapshot.get(name, "absent").split(":")[0] != "pass":
            sys.exit("FAIL: switch/m3_compile_sweep.json has no 'pass' entry for %s" % name)


def check_unit_test():
    """Build switch/tests/ipc_guard.c against the pure core and run it."""
    with tempfile.TemporaryDirectory() as tmp:
        binary = Path(tmp) / "ipc_guard"
        build = subprocess.run(
            ["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-pthread", "-Iswitch/runtime",
             "switch/tests/ipc_guard.c", "switch/runtime/switch_ipc_guard.c", "-o", str(binary)],
            cwd=REPO, capture_output=True, text=True)
        if build.returncode != 0:
            sys.exit("FAIL: ipc guard unit test does not build:\n" + build.stderr[-1500:])
        run = subprocess.run([str(binary)], capture_output=True, text=True)
        if run.returncode != 0:
            sys.exit("FAIL: ipc guard unit test failed (exit %d):\n%s" % (run.returncode, run.stderr[-1500:]))


def main():
    check_unit_test()
    check_link_flags()
    check_glue_defines_every_wrapper()
    check_bounce_is_serialised()
    check_net_refuses_before_sending()
    check_heartbeat_reports_the_guard()
    check_sweep_knows_the_new_sources()
    print("switch ipc guard checks passed")


if __name__ == "__main__":
    main()
