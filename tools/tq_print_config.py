"""print-config: PRINT (never write) the owner-side settings each CLI needs, with why, doc URL and label."""
from dataclasses import dataclass

from tq_errors import InvalidInput

OFFICIAL, UNVERIFIED = "OFFICIAL", "UNVERIFIED"
CLAUDE_PERMISSIONS = "https://code.claude.com/docs/en/permissions.md"
CLAUDE_SANDBOX = "https://code.claude.com/docs/en/sandboxing.md"
CODEX_DOCS = "https://learn.chatgpt.com/docs/ (Codex config and sandbox pages, formerly developers.openai.com/codex)"
AGY_SANDBOX = "https://antigravity.google/docs/sandbox"
AGY_HEADLESS = "https://antigravity.google/docs/cli/headless"


@dataclass(frozen=True)
class Entry:
    label: str
    title: str
    where: str
    why: str
    doc: str
    snippet: str


def _claude_allow_entry():
    return Entry(
        OFFICIAL, "permissions.allow for the queue client", ".claude/settings.json (project) or user settings",
        "lets the skill and subagent run submit, wait, watch and status without a prompt (deny > ask > allow; "
        "compound commands need every part allowed). It also matches install-service and ensure-daemon, "
        "which are separate decisions: add them to permissions.deny to keep them manual.",
        CLAUDE_PERMISSIONS,
        '{"permissions": {"allow": ["Bash(python3 tools/tq.py:*)"],\n'
        '                 "deny": ["Bash(python3 tools/tq.py install-service:*)",\n'
        '                          "Bash(python3 tools/tq.py ensure-daemon:*)"]}}')


def _claude_sandbox_entry(queue):
    return Entry(
        UNVERIFIED, "sandbox writable path for worktree sessions", ".claude/settings.json",
        "the sandbox (off by default) makes only the working directory writable, so a session inside "
        ".worktrees/<name> cannot write %s; the settings key that adds a writable path was not in the "
        "docs read. Leave the sandbox off, or start the session at the main checkout." % queue,
        CLAUDE_SANDBOX, "(no verified key; Docker also cannot run in the sandbox, which is why the daemon "
        "runs outside it)")


def claude_entries(queue):
    return [_claude_allow_entry(), _claude_sandbox_entry(queue)]


def codex_entries(queue):
    return [
        Entry(OFFICIAL, "writable root for the queue directory", "~/.codex/config.toml",
              "Codex worktrees under .worktrees have a different workspace root than the main checkout's "
              "build/queue, which must be writable for submit and wait. `codex exec` defaults to read-only, so "
              "queue submissions need sandbox_mode = \"workspace-write\"; set it globally only if you accept "
              "that for every Codex session, otherwise choose it per run.",
              CODEX_DOCS,
              '[sandbox_workspace_write]\nwritable_roots = ["%s"]\n# only if you want workspace-write for all '
              'sessions:\n# sandbox_mode = "workspace-write"' % queue),
        Entry(UNVERIFIED, "Docker access and daemon survival inside the Codex sandbox", "(nothing to configure)",
              "not found in the docs read: do not rely on ensure-daemon from a Codex command; a daemon started "
              "there may lack Docker or die when the command exits. Start it with the systemd unit.",
              CODEX_DOCS, "python3 tools/tq.py install-service")]


def agy_entries(queue):
    return [
        Entry(OFFICIAL, "permissions.allow entry for the queue client", "agy settings (file path UNVERIFIED)",
              "agy asks before shell commands unless an allow rule matches; headless `agy -p` soft-denies "
              "unapproved actions and still exits 0 with a stderr notice.",
              AGY_HEADLESS, '"permissions": {"allow": ["command(python3 tools/tq.py ...)"]}'),
        Entry(UNVERIFIED, "write_file rule for the sandbox filesystem", "agy settings (file path UNVERIFIED)",
              "the sandbox (no network, project folder read-write) must be able to write %s; only the "
              "command(...) rule syntax appears in the docs read, so write_file(...) is a best guess." % queue,
              AGY_SANDBOX, '"permissions": {"allow": ["write_file(%s)"]}' % queue)]


BUILDERS = {"claude": claude_entries, "codex": codex_entries, "agy": agy_entries}


def render_entry(entry):
    lines = ["Setting: [%s] %s" % (entry.label, entry.title), "File: " + entry.where, "Why: " + entry.why,
             "Doc: " + entry.doc, "Snippet:"]
    return "\n".join(lines + entry.snippet.splitlines())


def render(context, cli):
    """Text for `cli`; the queue directory is the main checkout's (or TQ_ROOT)."""
    if cli not in BUILDERS:
        raise InvalidInput("unknown --cli %r (choose claude, codex or agy)" % cli)
    header = "# print-config --cli %s: printed only, nothing is written. Add these by hand." % cli
    return "\n\n".join([header] + [render_entry(entry) for entry in BUILDERS[cli](context.store.root)]) + "\n"
