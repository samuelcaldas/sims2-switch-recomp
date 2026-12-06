"""Sort the error-like lines of an emulator job log into known items and unknown ones.

A clean log has no unknown line: every E/W/S line of Ryujinx and every error-like SIMS2 line is either
environment noise that cannot be removed (ENV-*) or an open row of docs/sot/emulator-errors-todo.md (E*).
Usage: emulator_log_triage.py <job.log>   (exit 1 when an unknown line is found)
"""
import re
import sys
from collections import Counter
from dataclasses import dataclass, field
from pathlib import Path

UNKNOWN = "UNKNOWN"
COMPLETE_OUTPUT = "--- emulator output ---"
DUMP_MARKER = "=== SDMC ls BEGIN ==="
RYUJINX_LINE = re.compile(r"^\d\d:\d\d:\d\d\.\d{3} \|(\w)\| (\S+) (.*)$")
DEBUG_PREFIX = "OutputDebugString: "
ERROR_WORDS = re.compile(r"\b(error|fail\w*|invalid\w*|cannot|unsupported|missing|not found|no such|abort\w*|denied|"
                         r"timeout|timed out|lost|refused|unimplemented|exhausted|overflow|leak\w*|corrupt\w*|unavailable)\b", re.I)
PERIODIC = ("SIMS2_SWITCH_HEARTBEAT", "SIMS2_SWITCH_INI", "SIMS2_SWITCH_IPC_GUARD", "SIMS2_SWITCH_BACKING", "SIMS2_SWITCH_FS",
            "SIMS2_LOG [iostat]", "SIMS2_LOG [mem]", "SIMS2_LOG [machine]", "SIMS2_LOG [gl]")
KNOWN = (
    ("ENV-NPDM", re.compile(r"GetNpdm: NPDM file not found")),
    ("ENV-TIMEZONE", re.compile(r"TimeZoneBinary system title not found")),
    ("ENV-SDL-AUDIO-INFO", re.compile(r"SDL_GetDefaultAudioInfo failed")),
    ("ENV-STUB", re.compile(r"\bStubbed\.")),
    ("ENV-HID", re.compile(r"Hid Remap: No matching controllers found")),     # the container has no controller
    ("E3", re.compile(r"shader library .*is missing")),
    ("E4", re.compile(r"0 background program linkers|linker .*failed|need EGL_KHR_surfaceless_context")),
    ("E5", re.compile(r"JIT Cache Region \d+ exhausted")),
    ("E6", re.compile(r"LoadLibrary\(.*\): no such module")),
    ("E7", re.compile(r"GetInfo\(value: 0x0+\) = InvalidHandle")),
)


@dataclass(frozen=True)
class Verdict:
    identifier: str
    text: str


@dataclass
class Report:
    counts: Counter = field(default_factory=Counter)
    unknown: list = field(default_factory=list)

    @property
    def clean(self) -> bool:
        return not self.unknown


def is_candidate(level: str, text: str) -> bool:
    if text.startswith(DEBUG_PREFIX):
        payload = text[len(DEBUG_PREFIX):]
        return not payload.startswith(PERIODIC) and bool(ERROR_WORDS.search(payload))
    return level in "ESW" or "InvalidCurrentMemory" in text


def classify(line: str):
    """None for a line that is not an error candidate, else the Verdict naming its known item or UNKNOWN."""
    match = RYUJINX_LINE.match(line)
    if not match or not is_candidate(match[1], match[3].split(" ", 1)[-1] if " " in match[3] else match[3]):
        return None
    text = match[3]
    if "InvalidCurrentMemory" in text:
        return Verdict(UNKNOWN, line)
    for identifier, pattern in KNOWN:
        if pattern.search(text):
            return Verdict(identifier, line)
    return Verdict(UNKNOWN, line)


def complete_part(lines: list) -> list:
    start = next((i for i, text in enumerate(lines) if text.startswith(COMPLETE_OUTPUT)), -1)
    body = lines[start + 1:]
    stop = next((i for i, text in enumerate(body) if text.startswith(DUMP_MARKER)), len(body))
    return body[:stop]


def triage(lines: list) -> Report:
    report = Report()
    for text in complete_part(lines):
        verdict = classify(text)
        if verdict is None:
            continue
        report.counts[verdict.identifier] += 1
        if verdict.identifier == UNKNOWN:
            report.unknown.append(verdict.text)
    return report


def main(arguments: list) -> int:
    if len(arguments) != 1:
        print(__doc__)
        return 2
    report = triage(Path(arguments[0]).read_text(encoding="utf-8", errors="replace").split("\n"))
    for identifier, count in sorted(report.counts.items()):
        print("%-13s %6d" % (identifier, count))
    for text in report.unknown[:50]:
        print("UNKNOWN: " + text[:240])
    print("CLEAN" if report.clean else "NOT CLEAN: %d unknown line(s)" % len(report.unknown))
    return 0 if report.clean else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
