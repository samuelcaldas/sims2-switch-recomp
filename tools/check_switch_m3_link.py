#!/usr/bin/env python3
"""Task 14a check: the M3 NRO links the host runtime with the patched generated set.

Host part: unit tests of the pure helpers. Docker part: runs `build_switch_runtime.py --link` machinery
(never compiling objects itself; prints SKIPPED when docker or the object sets are absent) and fails on
`multiple definition`, `undefined reference`, relocation overflow, `host_runtime_stubs` in the link map, or a
broken native override (`sub_A08264A0` from crt_native only, `sub_A08264A0_lifted` from a generated object).
"""
import json
import os
import subprocess
import sys
from pathlib import Path

import build_switch_runtime as R
from switch_toolchain import DEFAULT_CONTEXT, DEFAULT_IMAGE

REPO_ROOT = Path(__file__).resolve().parent.parent
FORBIDDEN_PREFIXES = ("void_", "sub_", "s2_", "s2r_", "guest_mem_", "switch_", "compat_")
LINK_ERRORS = ("multiple definition", "undefined reference", "relocation truncated to fit")
NATIVE_SYMBOL = "sub_A08264A0"
STUBS_NAME = "host_runtime_stubs"
FIRST_UNDEFINED = Path("/tmp/switch-m3-link/undefined-first.txt")
SNAPSHOT = REPO_ROOT / "switch/m3_undefined_symbols.json"
ELF_IN_CONTAINER = "/out/%s.elf" % R.LINK_TARGET


def forbidden_undefined(symbols):
    """Names of undefined symbols that must come from this project, never from libnx or newlib."""
    return [name for name in symbols if name.startswith(FORBIDDEN_PREFIXES)]


def snapshot_diff(observed, snapshot):
    """(observed but not in snapshot, in snapshot but not observed), both sorted."""
    return sorted(set(observed) - set(snapshot)), sorted(set(snapshot) - set(observed))


def link_error_lines(output):
    return [line for line in output.splitlines() if any(marker in line for marker in LINK_ERRORS)]


def link_exit_problem(output):
    """A message when the first line `exit <n>` of run_link output is not `exit 0`, else an empty list."""
    first = output.splitlines()[0] if output else "exit ?"
    return [] if first == "exit 0" else ["the link did not succeed (%s)" % first]


def defines_symbol(nm_output, symbol):
    """True when `nm` output lists `symbol` as a defined text symbol (T or t)."""
    for line in nm_output.splitlines():
        fields = line.split()
        if len(fields) >= 3 and fields[-1] == symbol and fields[-2] in ("T", "t"):
            return True
    return False


def nm_undefined_names(nm_output):
    """Sorted names listed as undefined (`U`) by `nm -u`; weak undefined (`w`, `v`) are not link inputs."""
    names = [line.split()[-1] for line in nm_output.splitlines() if line.split()[:1] == ["U"]]
    return sorted(set(names))


def snapshot_symbols(data):
    """Flat sorted symbol list of a snapshot document: {"groups": [{"comment": str, "symbols": [str]}]}."""
    groups = data.get("groups", [])
    unjustified = [group for group in groups if not group.get("comment")]
    if unjustified:
        raise ValueError("a snapshot group has no comment")
    return sorted(name for group in groups for name in group["symbols"])


def snapshot_problems(observed, snapshot):
    """Problems when the observed undefined list is forbidden or differs from the reviewed snapshot."""
    added, removed = snapshot_diff(observed, snapshot)
    problems = ["forbidden undefined symbol: " + name for name in forbidden_undefined(observed)]
    problems += ["undefined symbol not in the snapshot: " + name for name in added]
    return problems + ["snapshot symbol no longer undefined: " + name for name in removed]


def run_unit_tests():
    assert forbidden_undefined(["memcpy", "void_x", "sub_1", "s2r_y", "guest_mem_z", "switch_a", "compat_b",
                                "svcBreak", "voidx"]) == ["void_x", "sub_1", "s2r_y", "guest_mem_z",
                                                           "switch_a", "compat_b"]
    assert forbidden_undefined([]) == []
    assert snapshot_diff(["a", "b"], ["b", "c"]) == (["a"], ["c"])
    assert snapshot_diff([], []) == ([], [])
    assert link_error_lines("ok\nx: multiple definition of `f'\ny: undefined reference to `g'\nz") == [
        "x: multiple definition of `f'", "y: undefined reference to `g'"]
    assert link_exit_problem("exit 0\nx") == [] and link_exit_problem("exit 2\nx") and link_exit_problem("")
    nm = "0000000000000010 T sub_A08264A0\n                 U other\n0000000000000020 T sub_A08264A0_lifted\n"
    assert defines_symbol(nm, "sub_A08264A0") and defines_symbol(nm, "sub_A08264A0_lifted")
    assert not defines_symbol("                 U sub_A08264A0\n", "sub_A08264A0")
    assert nm_undefined_names("                 U b\n                 U a\n                 w c\n0000 T d\n") == ["a", "b"]
    document = {"groups": [{"comment": "x", "symbols": ["b", "a"]}]}
    assert snapshot_symbols(document) == ["a", "b"] and snapshot_symbols({}) == []
    try:
        snapshot_symbols({"groups": [{"symbols": ["a"]}]})
        raise AssertionError("an uncommented group must be rejected")
    except ValueError:
        pass
    assert snapshot_problems(["a"], ["a"]) == []
    assert len(snapshot_problems(["a", "void_x"], ["a", "gone"])) == 3
    print("unit tests OK")


def skip_reason(context):
    try:
        R.require_docker(context)
    except SystemExit as error:
        return str(error)
    return R.missing_link_objects()


def nm_text(prefix, image, objects):
    env = dict(os.environ, SIMS2_UID=str(os.getuid()), SIMS2_GID=str(os.getgid()))
    done = subprocess.run(prefix + ["toolchain", "aarch64-none-elf-nm"] + objects,
                          capture_output=True, text=True, env=env)
    if done.returncode != 0:
        raise SystemExit("nm failed: " + done.stderr.strip())
    return done.stdout


def check_native_override(prefix, image):
    """crt_native defines the native symbol; exactly the generated objects define `_lifted`."""
    native = nm_text(prefix, image, ["/runtime_obj/android__host__crt_native.c.o"])
    if not defines_symbol(native, NATIVE_SYMBOL):
        return ["crt_native does not define " + NATIVE_SYMBOL]
    generated = nm_text(prefix, image, sorted("/gen_obj/" + path.name for path in R.GEN_PATCHED.glob("*.o")))
    problems = ["a generated object defines " + NATIVE_SYMBOL] if defines_symbol(generated, NATIVE_SYMBOL) else []
    return problems + ([] if defines_symbol(generated, NATIVE_SYMBOL + "_lifted")
                       else [NATIVE_SYMBOL + "_lifted is defined by no generated object"])


def check_snapshot(prefix, image):
    """Compare `nm -u` of the linked ELF with the reviewed snapshot (a snapshot, not an allowlist)."""
    observed = nm_undefined_names(nm_text(prefix, image, ["-u", ELF_IN_CONTAINER]))
    if not SNAPSHOT.is_file():
        return ["snapshot missing: " + str(SNAPSHOT.relative_to(REPO_ROOT))] + snapshot_problems(observed, [])[:10]
    return snapshot_problems(observed, snapshot_symbols(json.loads(SNAPSHOT.read_text())))


def check_link(context, image):
    prefix = R.link_prefix(context)
    output = R.run_link(prefix, image)
    problems = link_exit_problem(output) + link_error_lines(output)
    FIRST_UNDEFINED.parent.mkdir(parents=True, exist_ok=True)
    FIRST_UNDEFINED.write_text(output)
    if STUBS_NAME in R.read_link_map():
        problems.append(STUBS_NAME + " appears in the link map")
    return problems + ([] if problems else check_native_override(prefix, image) + check_snapshot(prefix, image))


def main():
    run_unit_tests()
    context = os.environ.get("SIMS2_DOCKER_CONTEXT", DEFAULT_CONTEXT)
    reason = skip_reason(context)
    if reason:
        print("SKIPPED link: " + reason)
        return 0
    problems = check_link(context, DEFAULT_IMAGE)
    for problem in problems[:40]:
        print("FAIL: " + problem, file=sys.stderr)
    print("switch m3 link " + ("FAILED (%d problems)" % len(problems) if problems else "OK"))
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
