"""Fixture tests for the emulator-results rows check in check_switch_m3_facts.py."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import check_switch_m3_facts as facts  # noqa: E402

SHA = "a" * 64
STOP = "SIMS2_SWITCH_STOP trap 0x00401000"
PRESENT = "SIMS2_SWITCH_FIRST_PRESENT frame=1"
THREAD = "SIMS2_SWITCH_GAME_THREAD stack_sz=67108816"


def row(run, **override):
    cells = {"run": run, "exit": "0", "sha": SHA, "entry": "SIMS2_SWITCH_GUEST_ENTRY 0x0041f2a0",
             "stage": "pe_loaded", "stop": STOP, "present": PRESENT, "imports": "3", "thread": THREAD,
             "backing": "SIMS2_SWITCH_BACKING live=10 peak=12"}
    cells.update(override)
    return "| " + " | ".join(cells[name] for name in facts.ROW_COLUMNS) + " |"


def section(*rows):
    return "\n## Emulator results (EMULATOR-ONLY)\n\n" + "\n".join(rows) + "\n"


def expect_fail(label, text):
    try:
        facts.check_emulator_results(text)
    except AssertionError:
        return
    raise SystemExit("FAIL: fixture '%s' passed but must fail" % label)


def main():
    good = [row("run1"), row("run2"), row("run3")]
    facts.check_emulator_results(section(*good))
    expect_fail("NOT RUN row", section(good[0], good[1], row("run3", entry="NOT RUN (sdmc not supplied)")))
    expect_fail("NOT REACHED row", section(good[0], good[1], row("run3", entry="NOT REACHED")))
    expect_fail("non-zero exit", section(good[0], good[1], row("run3", exit="3")))
    expect_fail("differing STOP", section(good[0], good[1], row("run3", stop="SIMS2_SWITCH_STOP trap 0x00401004")))
    exc = "SIMS2_SWITCH_STOP exception pc=0x%s far=0x0"
    expect_fail("exception differing pc", section(row("run1", stop=exc % "10"), row("run2", stop=exc % "10"),
                                                  row("run3", stop=exc % "20")))
    expect_fail("no GAME_THREAD", section(good[0], good[1], row("run3", thread="-")))
    expect_fail("small stack", section(good[0], good[1], row("run3", thread="SIMS2_SWITCH_GAME_THREAD stack_sz=1048576")))
    expect_fail("bad reason", section(*[row(r, stop="SIMS2_SWITCH_STOP bogus x") for r in facts.EMULATOR_RUNS]))
    no_stop = [row(r, stop="none") for r in facts.EMULATOR_RUNS]
    facts.check_emulator_results(section(*no_stop))
    expect_fail("first present NOT REACHED", section(no_stop[0], no_stop[1], row("run3", stop="none", present="NOT REACHED")))
    expect_fail("no first present", section(*[row(r, present="-") for r in facts.EMULATOR_RUNS]))
    renderer = "SIMS2_SWITCH_STOP renderer-failed OpenGL ES: no config"
    expect_fail("renderer failed, no present", section(*[row(r, stop=renderer, present="-") for r in facts.EMULATOR_RUNS]))
    expect_fail("missing section", "no section here")
    print("switch m3 emulator rows OK")


if __name__ == "__main__":
    main()
