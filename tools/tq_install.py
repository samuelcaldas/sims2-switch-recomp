"""install-local: write the agent integration files from tools/tq_templates (idempotent)."""
from pathlib import Path

from tq_errors import InvalidInput

TEMPLATES = Path(__file__).resolve().parent / "tq_templates"
BEGIN_MARKER = "<!-- BEGIN test-queue (managed by tools/tq.py install-local) -->"
END_MARKER = "<!-- END test-queue -->"
WHOLE_FILES = {".claude/skills/test-queue/SKILL.md": "SKILL.md",
               ".claude/agents/test-queue.md": "claude-agent.md"}
SECTION_FILES = ("AGENTS.md", "GEMINI.md", "CLAUDE.md")


def write_whole_file(target, template, force):
    wanted = (TEMPLATES / template).read_text()
    if not target.exists():
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text(wanted)
        return "created"
    current = target.read_text()
    if current == wanted:
        return "unchanged"
    if not force:
        return "kept-edited"
    target.write_text(wanted)
    return "updated"


def managed_section():
    return "%s\n%s\n%s\n" % (BEGIN_MARKER, (TEMPLATES / "agents-section.md").read_text().strip(), END_MARKER)


def replace_section(text, section):
    start, end = text.find(BEGIN_MARKER), text.find(END_MARKER)
    if (start == -1) != (end == -1) or end < start:
        raise InvalidInput("unbalanced test-queue markers; fix the file by hand")
    if start == -1:
        separator = "" if not text else ("\n" if text.endswith("\n") else "\n\n")
        return text + separator + ("\n" if text else "") + section
    return text[:start] + section.rstrip("\n") + text[end + len(END_MARKER):]


def write_section(target):
    existed = target.exists()
    current = target.read_text() if existed else ""
    updated = replace_section(current, managed_section())
    if existed and updated == current:
        return "unchanged"
    target.write_text(updated)
    return "updated" if existed else "created"


def install_local(root, force=False):
    """Install into `root`; return {relative path: created|updated|unchanged|kept-edited}."""
    root = Path(root)
    report = {name: write_whole_file(root / name, template, force) for name, template in WHOLE_FILES.items()}
    report.update({name: write_section(root / name) for name in SECTION_FILES})
    return report
