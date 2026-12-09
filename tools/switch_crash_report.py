#!/usr/bin/env python3
"""Symbolize an Atmosphere crash report of the Switch build (E17 triage).

Purpose: after a console crash, turn atmosphere/crash_reports/<n>_<program id>.log into names: the break site, the
crashed thread's frames and the other threads, resolved against the link map of the build that ran.
libnx ends every handled exception with svcBreak, so a report whose PC is svcBreak and whose LR is
__libnx_exception_returnentry+0x14 is a native CPU exception; the report cannot say which one, the
SIMS2_SWITCH_EXCEPTION line of the launcher log can (pass the log segments with --log, oldest first).
The report has no build id (Module Id is all zero): a map of another build gives plausible but wrong names. The check
that this tool can make is the break site: for a User Break, PC must be inside svcBreak, else it warns.
Inputs:
    report         the Atmosphere crash report text file (.log)
    --map PATH     link map of the build that crashed (required, see above)
    --log PATH     a launcher log segment (repeatable, oldest first): the last SIMS2_SWITCH_EXCEPTION line is decoded
                   and the first SIMS2_SWITCH_BUILD line is shown next to the map
    --out PATH     result file (default: outputs/switch_crash_report/<report name>.md under the repo root; named after
                   the input, so a rerun gives the same file)
    --frames N     frames listed per other thread (default 8)
Environment: none.
Output: a markdown file; stdout gets a one-line summary and, last, "report: <path>".
Example:
    python3 tools/switch_crash_report.py tmp/switch-logs-after-run/20261209-163111/01796844055_010089a0197e4000.log \
        --map build/switch/m3/sims2_m3.map --log tmp/switch-logs-after-run/20261209-163111/sims2-log.txt
"""
import argparse
import hashlib
import re
import sys
from dataclasses import dataclass, field
from pathlib import Path

import switch_exception_decode as decode
import switch_symbolize

ROOT = Path(__file__).resolve().parent.parent
OUT_DIR = ROOT / "outputs" / "switch_crash_report"
DEFAULT_OTHER_FRAMES = 8
BREAK_FUNCTION = "svcBreak"
EXCEPTION_RETURN = "__libnx_exception_returnentry"
BUILD_MARKER = "SIMS2_SWITCH_BUILD"
SECTIONS = {"Process Info:": "process", "Exception Info:": "exception", "Crashed Thread Info:": "crashed",
            "Module Info:": "module", "Thread Report:": "threads"}
THREAD_HEADER = re.compile(r"^Threads\[\d+\]:")
RESULT_LINE = re.compile(r"^Result:\s+(\S.*)$")
FIELD_LINE = re.compile(r"^\s+([^:]+?):\s+(\S.*)$")
PROCESS_FIELDS = {"Process Name": "process_name", "Program ID": "program_id"}
EXCEPTION_FIELDS = {"Type": "exception_type", "Break Reason": "break_reason"}
THREAD_FIELDS = {"Thread ID": "thread_id", "Stack Region": "stack_region"}
REGISTERS = ("FP", "LR", "SP", "PC")

NATIVE_EXCEPTION = (
    "A native CPU exception: libnx ends every handled exception with svcBreak from __libnx_exception_returnentry, so "
    "this report shows that break, not the fault (only the frame pointer chain is the faulting thread's). The fault "
    "itself (esr, far, pc) is the SIMS2_SWITCH_EXCEPTION line of the launcher log (builds with the exception handler "
    "fix); pass the log segments with --log. Older builds lost it: the file log was full.")
DIRECT_BREAK = "svcBreak called directly (an abort, an assert or a fatal path): the frames below name the caller."
MAP_MISMATCH = (
    "WARNING: PC is not in svcBreak although the report says User Break, so the map may not match this build (the "
    "report has no build id). The names below may be wrong.")


class NotACrashReport(ValueError):
    """The text is not an Atmosphere crash report."""


@dataclass
class Thread:
    thread_id: str = ""
    stack_region: str = ""
    registers: dict = field(default_factory=dict)
    frames: list = field(default_factory=list)


@dataclass
class CrashReport:
    result: str = ""
    process_name: str = ""
    program_id: str = ""
    exception_type: str = ""
    exception_address: int = 0
    break_reason: str = ""
    module_name: str = ""
    module_base: int = 0
    module_end: int = 0
    crashed: Thread = field(default_factory=Thread)
    threads: list = field(default_factory=list)


def first_address(value):
    """The leading hex number of 'addr', 'addr (module + 0xoff)' or 'start-end'."""
    return int(re.split(r"[\s-]", value, maxsplit=1)[0], 16)


def set_text(target, fields, key, value):
    attribute = fields.get(key)
    if attribute:
        setattr(target, attribute, value)


def read_process(report, _thread, key, value):
    set_text(report, PROCESS_FIELDS, key, value)


def read_exception(report, _thread, key, value):
    set_text(report, EXCEPTION_FIELDS, key, value)
    if key == "Address":
        report.exception_address = first_address(value)


def read_module(report, _thread, key, value):
    """Only the first module is kept: it is the executable the frames are symbolized against."""
    if key == "Address" and not report.module_end:
        start, end = value.split("-")
        report.module_base, report.module_end = int(start, 16), int(end, 16)
    if key == "Name" and not report.module_name:
        report.module_name = value


def read_thread(_report, thread, key, value):
    set_text(thread, THREAD_FIELDS, key, value)
    if key in REGISTERS:
        thread.registers[key] = first_address(value)
    if key.startswith("ReturnAddress["):
        thread.frames.append(first_address(value))


READERS = {"process": read_process, "exception": read_exception, "module": read_module, "crashed": read_thread,
           "thread": read_thread}


def enter_section(report, line, section, thread):
    """(section, thread) after a line: a top-level header starts a section, Threads[n] starts a thread."""
    if line in SECTIONS:
        return SECTIONS[line], (report.crashed if SECTIONS[line] == "crashed" else None)
    if THREAD_HEADER.match(line):
        thread = Thread()
        report.threads.append(thread)
        return "thread", thread
    return section, thread


def read_line(report, section, thread, line):
    result = RESULT_LINE.match(line)
    if result:
        report.result = result.group(1)
    pair = FIELD_LINE.match(line)
    reader = READERS.get(section)
    if pair and reader:
        reader(report, thread, pair.group(1), pair.group(2))


def parse_report(text):
    """The CrashReport of an Atmosphere crash report text. Throws NotACrashReport."""
    lines = text.splitlines()
    if not lines or "Crash Report" not in lines[0]:
        raise NotACrashReport("not an Atmosphere crash report: first line %r" % (lines[:1],))
    report, section, thread = CrashReport(), "", None
    for line in lines:
        section, thread = enter_section(report, line, section, thread)
        read_line(report, section, thread, line)
    return report


def to_elf(report, address):
    """The ELF address of a runtime address inside the module, else None."""
    if report.module_base <= address < report.module_end:
        return address - report.module_base
    return None


def symbol_of(report, table, address):
    """'function+0xoff', or '' for an address outside the module."""
    elf = to_elf(report, address) if address is not None else None
    return "" if elf is None else table.name(elf)


def describe(report, table, address):
    elf = to_elf(report, address)
    if elf is None:
        return "0x%x (outside %s)" % (address, report.module_name or "the module")
    return "%s [elf 0x%x]" % (table.name(elf), elf)


def reading(report, table):
    """What the break site says about the crash."""
    registers = report.crashed.registers
    pc = symbol_of(report, table, registers.get("PC"))
    lr = symbol_of(report, table, registers.get("LR"))
    if pc.startswith(BREAK_FUNCTION):
        return NATIVE_EXCEPTION if lr.startswith(EXCEPTION_RETURN) else DIRECT_BREAK
    if report.exception_type == "User Break":
        return MAP_MISMATCH
    return "Exception type %s: the registers of the crashed thread are the fault." % report.exception_type


def report_block(report, table):
    return "\n".join([
        "## Report",
        "- Result: %s" % report.result,
        "- Process: %s (program %s)" % (report.process_name, report.program_id),
        "- Exception: %s at %s, break reason %s" % (report.exception_type,
                                                     describe(report, table, report.exception_address),
                                                     report.break_reason),
        "- Module: %s 0x%x-0x%x" % (report.module_name, report.module_base, report.module_end)])


def break_block(report, table):
    registers = report.crashed.registers
    rows = ["- %s: %s" % (name, describe(report, table, registers[name])) for name in ("PC", "LR") if name in registers]
    return "\n".join(["## Break site"] + rows + ["", reading(report, table)])


def frame_rows(report, table, frames):
    return ["  #%02d %s" % (index, describe(report, table, address)) for index, address in enumerate(frames)]


def crashed_block(report, table):
    thread = report.crashed
    title = "## Crashed thread %s (%d frames)" % (thread.thread_id, len(thread.frames))
    return "\n".join([title] + frame_rows(report, table, thread.frames))


def facts_block(report, table, facts):
    """The decoded SIMS2_SWITCH_EXCEPTION line, named with the report's symbols; flags a line of another run."""
    if facts is None:
        return ""
    lines = ["## Exception facts (SIMS2_SWITCH_EXCEPTION)"]
    lines += ["- " + line for line in decode.decode(facts, table.name)]
    base = facts.get("base")
    if base is not None and base != report.module_base:
        lines.append("- WARNING: this line is from another run: its module base 0x%x differs from the report's "
                     "0x%x (the base changes at every launch)." % (base, report.module_base))
    return "\n".join(lines)


def thread_rows(report, table, thread, frames):
    flag = " <- crashed" if thread.thread_id == report.crashed.thread_id else ""
    pc = symbol_of(report, table, thread.registers.get("PC")) or "outside the module"
    lr = symbol_of(report, table, thread.registers.get("LR")) or "outside the module"
    head = "- %s stack %s%s\n    PC %s, LR %s" % (thread.thread_id, thread.stack_region, flag, pc, lr)
    return [head] + ["  " + row for row in frame_rows(report, table, thread.frames[:frames])]


def threads_block(report, table, frames):
    rows = [row for thread in report.threads for row in thread_rows(report, table, thread, frames)]
    return "\n".join(["## Threads (%d)" % len(report.threads)] + rows)


def render(report, table, facts=None, notes=(), frames=DEFAULT_OTHER_FRAMES):
    """The markdown text: report, break site, crashed thread, decoded exception facts, other threads, notes."""
    blocks = [report_block(report, table), break_block(report, table), crashed_block(report, table)]
    blocks += [facts_block(report, table, facts), threads_block(report, table, frames)]
    blocks += ["## Notes\n" + "\n".join("- " + note for note in notes)] if notes else []
    return "\n\n".join(block for block in blocks if block) + "\n"


def last_matching_line(paths, marker):
    """The last line containing marker in the files (given oldest first), or None."""
    found = None
    for path in paths:
        for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
            found = line if marker in line else found
    return found


def first_matching_line(paths, marker):
    for path in paths:
        for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
            if marker in line:
                return line
    return None


def describe_map(map_path):
    digest = hashlib.sha256(map_path.read_bytes()).hexdigest()[:16]
    return "map: %s (sha256 %s..., %d bytes): it must be the map of the build that crashed" % (
        map_path, digest, map_path.stat().st_size)


def notes_for(map_path, logs, facts_line):
    notes = [describe_map(map_path)]
    build = first_matching_line(logs, BUILD_MARKER)
    notes.append("build in the log: %s" % (build or "no %s line in the given logs" % BUILD_MARKER))
    if logs and facts_line is None:
        notes.append("no %s line in the given logs (a build before the exception handler fix, or the line rolled out)"
                     % decode.MARKER)
    return notes


def parse_args(argv):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("report", type=Path)
    parser.add_argument("--map", type=Path, required=True, dest="map_path")
    parser.add_argument("--log", type=Path, action="append", default=[], dest="logs")
    parser.add_argument("--out", type=Path)
    parser.add_argument("--frames", type=int, default=DEFAULT_OTHER_FRAMES)
    return parser.parse_args(argv)


def missing_input(args):
    """The first input file that does not exist, or None (validated before any work)."""
    return next((path for path in [args.report, args.map_path] + args.logs if not path.is_file()), None)


def main(argv=None):
    args = parse_args(argv)
    missing = missing_input(args)
    if missing is not None:
        print("ERROR: no such file: %s" % missing, file=sys.stderr)
        return 2
    try:
        report = parse_report(args.report.read_text(encoding="utf-8", errors="replace"))
        line = last_matching_line(args.logs, decode.MARKER)
        facts = decode.parse_exception_line(line) if line else None
    except ValueError as error:
        print("ERROR: %s" % error, file=sys.stderr)
        return 2
    table = switch_symbolize.load_symbol_table(args.map_path)
    out = args.out or OUT_DIR / (args.report.stem + ".md")
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(render(report, table, facts, notes_for(args.map_path, args.logs, line), args.frames),
                   encoding="utf-8")
    print("break: %s <- %s" % (symbol_of(report, table, report.crashed.registers.get("PC")),
                               symbol_of(report, table, report.crashed.registers.get("LR"))))
    print("report: %s" % out)
    return 0


if __name__ == "__main__":
    sys.exit(main())
