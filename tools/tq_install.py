"""install-local: write the agent integration files from tools/tq_templates (idempotent, per CLI)."""
from pathlib import Path

from tq_errors import InvalidInput
from tq_files import write_text_file

TEMPLATES = Path(__file__).resolve().parent / "tq_templates"
BEGIN_MARKER = "<!-- BEGIN test-queue (managed by tools/tq.py install-local) -->"
END_MARKER = "<!-- END test-queue -->"
SHARED_SKILL = (".agents/skills/test-queue/SKILL.md", "agents-skill.md")
# (relative path, template, kind): kind is whole | block-top | block-end | pointer.
CLI_FILES = {
    "claude": ((".claude/skills/test-queue/SKILL.md", "claude-skill.md", "whole"),
               (".claude/agents/test-queue.md", "claude-agent.md", "whole"),
               ("CLAUDE.md", "agents-section.md", "block-top")),
    "codex": (SHARED_SKILL + ("whole",),
              (".agents/skills/test-queue/agents/openai.yaml", "agents-openai.yaml", "whole"),
              (".codex/agents/test-queue.toml", "codex-agent.toml", "whole"),
              ("AGENTS.md", "agents-section.md", "block-end")),
    "agy": (SHARED_SKILL + ("whole",),
            (".agents/agents/test-queue.md", "agy-agent.md", "whole"),
            ("AGENTS.md", "agents-section.md", "block-end"),
            ("GEMINI.md", "gemini-pointer.md", "pointer")),
}


def managed_section(template):
    return "%s\n%s\n%s\n" % (BEGIN_MARKER, (TEMPLATES / template).read_text().strip(), END_MARKER)


def replace_section(text, section, at_top=False):
    """Replace the marked block in place; add it at the end (or the top) when absent."""
    start, end = text.find(BEGIN_MARKER), text.find(END_MARKER)
    if (start == -1) != (end == -1) or end < start:
        raise InvalidInput("unbalanced test-queue markers; fix the file by hand")
    if start != -1:
        return text[:start] + section.rstrip("\n") + text[end + len(END_MARKER):]
    if not text:
        return section
    if at_top:
        return section + "\n" + text
    return text + ("" if text.endswith("\n") else "\n") + "\n" + section


def write_section(target, template, at_top=False):
    existed = target.exists()
    current = target.read_text() if existed else ""
    updated = replace_section(current, managed_section(template), at_top)
    if existed and updated == current:
        return "unchanged"
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_text(updated)
    return "updated" if existed else "created"


def write_entry(root, entry, force):
    name, template, kind = entry
    if kind == "whole":
        return write_text_file(root / name, (TEMPLATES / template).read_text(), force)
    return write_section(root / name, template, at_top=kind == "block-top")


def selected_entries(cli):
    if cli != "all" and cli not in CLI_FILES:
        raise InvalidInput("unknown --cli %r (choose claude, codex, agy or all)" % cli)
    entries = {}
    for name in (CLI_FILES if cli == "all" else [cli]):
        entries.update({entry[0]: entry for entry in CLI_FILES[name]})
    return list(entries.values())


def install_local(root, force=False, cli="all"):
    """Install into `root`; return {relative path: created|updated|unchanged|kept-edited}."""
    root = Path(root)
    return {entry[0]: write_entry(root, entry, force) for entry in selected_entries(cli)}
