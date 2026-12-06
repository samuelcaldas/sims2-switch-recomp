"""Self-test for check_switch_all.py using fake child scripts in a temp dir."""
import sys
import tempfile
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
sys.path.insert(0, str(TOOLS))

import check_switch_all as aggregate  # noqa: E402

SCRIPT_PASS = "print('all good')\n"
SCRIPT_FAIL = "import sys\nprint('broken')\nsys.exit(1)\n"
SCRIPT_NOTE = "print('PASS (2 identity checks SKIPPED, not verified)')\n"


def write_script(directory, name, body):
    path = directory / name
    path.write_text(body)
    return aggregate.Check(path, needs_docker=name.startswith("docker_"))


def run(checks, docker_reason=None, require_all=False):
    results = aggregate.run_checks(checks, docker_reason)
    return results, aggregate.exit_code(results, require_all)


def statuses(results):
    return {result.name: result.status for result in results}


def check_failing_child(directory):
    results, code = run([write_script(directory, "ok.py", SCRIPT_PASS),
                         write_script(directory, "bad.py", SCRIPT_FAIL)])
    assert statuses(results) == {"ok.py": "PASS", "bad.py": "FAIL"}, statuses(results)
    assert code != 0, "failing child must give non-zero exit"


def check_skipped_child(directory):
    checks = [write_script(directory, "ok.py", SCRIPT_PASS),
              write_script(directory, "docker_build.py", SCRIPT_PASS)]
    results, code = run(checks, docker_reason="docker unreachable")
    assert statuses(results)["docker_build.py"] == "SKIPPED", statuses(results)
    assert "docker unreachable" in aggregate.format_table(results)
    assert "SKIPPED" in aggregate.format_table(results)
    assert code == 0, "skip alone must not fail without --require-all"
    _, strict = run(checks, docker_reason="docker unreachable", require_all=True)
    assert strict != 0, "--require-all must fail when a check is skipped"


def check_all_pass(directory):
    results, code = run([write_script(directory, "ok.py", SCRIPT_PASS),
                         write_script(directory, "docker_build.py", SCRIPT_PASS)])
    assert set(statuses(results).values()) == {"PASS"}
    assert run([], require_all=True)[1] == 0 and code == 0


def check_child_note_surfaced(directory):
    results, code = run([write_script(directory, "guards.py", SCRIPT_NOTE)])
    assert statuses(results) == {"guards.py": "PASS"}
    assert "SKIPPED, not verified" in aggregate.format_table(results)
    assert code == 0


def guards_check(base):
    checks = aggregate.discover_checks(base)
    return [check for check in checks if check.path.name == aggregate.GUARDS_SCRIPT][0]


def check_guards_with_base():
    guards = guards_check("abc123")
    assert guards.arguments == ("--base", "abc123"), guards.arguments
    assert guards.note == ""


def check_guards_without_base(directory):
    guards = guards_check(None)
    assert guards.arguments == () and aggregate.NO_BASE_NOTE in guards.note
    assert "identity checks NOT run; not verified" in aggregate.NO_BASE_NOTE
    fake = aggregate.Check(write_script(directory, "guards.py", "print('PASS')\n").path,
                           note=guards.note)
    results, code = run([fake])
    assert statuses(results) == {"guards.py": "PASS"} and code == 0
    assert "identity checks NOT run; not verified" in aggregate.format_table(results)


def check_discovery():
    names = [check.path.name for check in aggregate.discover_checks()]
    assert "check_switch_all.py" not in names
    for expected in ("check_switch_docs.py", "check_page_pool.py", "check_platform_guards.py",
                     "check_guest_mem.py", "check_switch_nro.py"):
        assert expected in names, "not discovered: " + expected
    nro = [check for check in aggregate.discover_checks() if check.path.name == "check_switch_nro.py"]
    assert nro[0].needs_docker


def check_unprepared_worktree_abort(directory):
    """Unprepared worktree (missing build/ or empty reference/*) must abort early with one message."""
    raw = directory / "raw_wt"
    raw.mkdir()
    reason = aggregate.unprepared_worktree_reason(raw)
    assert reason and "worktree nao preparado: rode prepare_worktree.py" in reason, reason

    ready = directory / "ready_wt"
    (ready / "build").mkdir(parents=True)
    for sub in ("reference/libnx", "reference/dlmalloc", "reference/mojoshader"):
        d = ready / sub
        d.mkdir(parents=True)
        (d / "marker").write_text("ok")
    assert aggregate.unprepared_worktree_reason(ready) is None


SCRIPT_EXCLUSIVE = (
    "import os, sys, time\n"
    "lock = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'shared.lock')\n"
    "try:\n"
    "    fd = os.open(lock, os.O_CREAT | os.O_EXCL)\n"
    "except FileExistsError:\n"
    "    print('shared build tree used concurrently'); sys.exit(1)\n"
    "time.sleep(0.4)\n"
    "os.close(fd); os.remove(lock)\n"
    "print('exclusive ok')\n"
)


def check_shared_build_serial():
    """Checks that write or read build/switch must not run in the parallel pool (m3_link vs m3_sweep race)."""
    with tempfile.TemporaryDirectory() as tmp:
        directory = Path(tmp)
        checks = []
        for index in range(4):
            path = directory / ("shared_%d.py" % index)
            path.write_text(SCRIPT_EXCLUSIVE)
            checks.append(aggregate.Check(path, shared_build=True))
        results = aggregate.run_checks(checks)
        assert all(result.status == aggregate.PASS for result in results), results
    names = {check.path.name: check for check in aggregate.discover_checks()}
    for name in ("check_switch_m3_link.py", "check_switch_m3_sweep.py", "check_switch_m2_link.py",
                 "check_switch_nro_icon.py", "check_switch_object_staleness.py"):
        assert names[name].shared_build, name


def main():
    with tempfile.TemporaryDirectory() as temporary:
        directory = Path(temporary)
        check_failing_child(directory)
        check_skipped_child(directory)
        check_all_pass(directory)
        check_child_note_surfaced(directory)
        check_guards_without_base(directory)
        check_unprepared_worktree_abort(directory)
    check_guards_with_base()
    check_discovery()
    check_shared_build_serial()
    print("switch aggregate self-test OK")


if __name__ == "__main__":
    main()


def test_fast_slow_grouping():
    import check_switch_all
    checks = check_switch_all.discover_checks()
    fast = check_switch_all.filter_checks(checks, group="fast")
    slow = check_switch_all.filter_checks(checks, group="slow")
    assert fast and slow
    assert all(not c.needs_docker for c in fast)
    assert all(c.needs_docker for c in slow)
    assert len(fast) + len(slow) == len(checks)
