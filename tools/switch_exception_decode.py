#!/usr/bin/env python3
"""Decode the SIMS2_SWITCH_EXCEPTION log line of a native CPU exception (switch/runtime/switch_exception_detail.c).

Purpose: libnx ends every handled exception with svcBreak, so the Atmosphere crash report only shows that break. The
exception handler logs the facts of the fault (desc, esr, pc, far, lr, sp, fp, the guest address and the module base)
on one line; this module turns the numbers into words: the exception class, read or write, the kind of fault, the
function of the faulting pc, the guest address that was touched and whether that address is next to the faulting stack
pointer (a stack-overflow suspect).
Used by tools/switch_crash_report.py; also runnable alone on a log line.
Inputs: a log line (argument) containing SIMS2_SWITCH_EXCEPTION; optionally --map (the build's link map) to name the pc.
Environment: none. Output: the decoded lines on stdout.
Example: python3 tools/switch_exception_decode.py "SIMS2_SWITCH_EXCEPTION desc=0x101 esr=0x96000045 pc=0x1 far=0x2"
"""
import argparse
import re
import sys
from pathlib import Path

import switch_symbolize

MARKER = "SIMS2_SWITCH_EXCEPTION"
FIELD = re.compile(r"(\w+)=(\S+)")
DESCRIPTIONS = {0x100: "InstructionAbort", 0x101: "Other (a data abort lands here)", 0x102: "MisalignedPC",
                0x103: "MisalignedSP", 0x104: "Trap", 0x106: "SError", 0x301: "BadSVC"}
CLASSES = {0x00: "unknown reason", 0x07: "FP/SIMD trap", 0x0E: "illegal execution state", 0x15: "SVC",
           0x18: "system register trap", 0x20: "instruction abort (lower EL)", 0x21: "instruction abort (same EL)",
           0x22: "PC alignment fault", 0x24: "data abort (lower EL)", 0x25: "data abort (same EL)",
           0x26: "SP alignment fault", 0x2F: "SError", 0x3C: "BRK instruction"}
ABORT_CLASSES = (0x20, 0x21, 0x24, 0x25)
DATA_ABORT_CLASSES = (0x24, 0x25)
FAULT_KINDS = ("address size fault", "translation fault", "access flag fault", "permission fault")
WRITE_NOT_READ = 0x40
ALIGNMENT_FAULT = 0x21
EXTERNAL_ABORT = 0x10
TRANSLATION_FAULT = 1
# A frame of the lifted code is far smaller than this; a fault address farther from sp is another memory area.
STACK_WINDOW = 256 * 1024


def parse_exception_line(line):
    """The key=value fields of a SIMS2_SWITCH_EXCEPTION line as ints (guest=none becomes None).

    Throws ValueError when the line has no marker or a value is not hexadecimal."""
    start = line.find(MARKER)
    if start < 0:
        raise ValueError("not a %s line: %r" % (MARKER, line[:60]))
    return {key: None if value == "none" else int(value, 16) for key, value in FIELD.findall(line[start:])}


def describe_fault(status):
    """The fault status code of an abort (DFSC or IFSC) in words."""
    if status == ALIGNMENT_FAULT:
        return "alignment fault"
    if status == EXTERNAL_ABORT:
        return "synchronous external abort"
    if status >= EXTERNAL_ABORT:
        return "fault status 0x%02x" % status
    return "%s, level %d" % (FAULT_KINDS[status >> 2], status & 3)


def describe_syndrome(esr):
    """The exception class of esr and, for an abort, read or write and the kind of fault."""
    kind = esr >> 26
    parts = [CLASSES.get(kind, "exception class 0x%02x" % kind)]
    if kind in DATA_ABORT_CLASSES:
        parts.append("write" if esr & WRITE_NOT_READ else "read")
    if kind in ABORT_CLASSES:
        parts.append(describe_fault(esr & 0x3F))
    return ", ".join(parts)


def describe_address(label, value, base, name_of):
    """'label: function+0xoff [elf 0x...]' for a runtime address inside the module, else the raw address."""
    if value is None:
        return "%s: n/a" % label
    if base is None or value < base:
        return "%s: 0x%x" % (label, value)
    return "%s: %s [elf 0x%x]" % (label, name_of(value - base), value - base)


def describe_fault_address(facts):
    """The far register, as a guest address when the handler found it inside the guest window."""
    far = facts.get("far", 0)
    if "guest" not in facts:
        return "fault address: 0x%x" % far
    if facts["guest"] is None:
        return "fault address: 0x%x (not in the guest window: a host pointer or a wild value)" % far
    return "fault address: guest address 0x%08x (far 0x%x)" % (facts["guest"], far)


def is_unmapped_data_access(esr):
    """True for a data abort whose fault status is a translation fault (nothing is mapped at the address)."""
    status = esr & 0x3F
    return (esr >> 26) in DATA_ABORT_CLASSES and status < EXTERNAL_ABORT and status >> 2 == TRANSLATION_FAULT


def describe_stack_relation(facts):
    """One line when the fault address is next to the faulting stack pointer, else no line.

    The sp of the line is the stack pointer at the fault (the crash report only shows the exception stack). A
    translation fault this close to sp means the thread ran off its stack: a suspicion, not a proof."""
    far, sp = facts.get("far"), facts.get("sp")
    if far is None or sp is None or abs(far - sp) > STACK_WINDOW:
        return []
    place = "%d bytes %s sp" % (abs(far - sp), "below" if far < sp else "above")
    if is_unmapped_data_access(facts.get("esr", 0)):
        return ["stack: fault address is %s and nothing is mapped there: stack overflow suspected (INFERRED)" % place]
    return ["stack: fault address is %s: the access is on the faulting thread's stack" % place]


def describe_exception(facts):
    """The first lines: the libnx description and the decoded syndrome (each only when the line carried it)."""
    lines = []
    if "desc" in facts:
        lines.append("exception: %s (desc 0x%x)" % (DESCRIPTIONS.get(facts["desc"], "unknown"), facts["desc"]))
    if "esr" in facts:
        lines.append("syndrome: %s (esr 0x%x)" % (describe_syndrome(facts["esr"]), facts["esr"]))
    return lines


def decode(facts, name_of):
    """Human lines for the parsed fields; name_of(elf_address) names a function."""
    base = facts.get("base")
    return describe_exception(facts) + [describe_fault_address(facts)] + describe_stack_relation(facts) + [
        describe_address("fault pc", facts.get("pc"), base, name_of),
        describe_address("lr", facts.get("lr"), base, name_of),
    ]


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("line", help="a log line with SIMS2_SWITCH_EXCEPTION")
    parser.add_argument("--map", type=Path, help="the link map of the build that ran (names the pc and lr)")
    args = parser.parse_args(argv)
    name_of = (switch_symbolize.load_symbol_table(args.map).name if args.map else lambda elf: "0x%x" % elf)
    try:
        print("\n".join(decode(parse_exception_line(args.line), name_of)))
    except ValueError as error:
        print("ERROR: %s" % error, file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main())
