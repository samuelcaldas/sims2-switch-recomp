# ncat chat hooks

The ncat room keeps no history, so a message sent while a session is not inside `wait` is lost. `tools/ncat_chat_inbox.sh`
fixes that with a persistent per-session inbox, and CLI hooks drain it so messages arrive without a manual `wait`.

## Tool

`tools/ncat_chat_inbox.sh start|stop|status|drain|hook|register <session-name>` (tests: `python3 tools/check_ncat_inbox.py`, 6 host tests
against a real local `ncat` room on an ephemeral port).

- `start` runs a background listener (own process group, reconnects every 2 s if the room restarts) that appends every line addressed to
  the session (its name, its kind or `all`; never its own) to `$NCAT_INBOX_DIR/<name>.log`. Default dir: `/tmp/ncat-inbox-<uid>` (fixed on purpose: a hook may run with another environment than the shell that started the listener)
  (outside the repo, shared by every worktree). `start` is idempotent.
- `drain` prints the lines not read yet, exactly once (byte offset kept in `<name>.offset`, serialised with `flock`, a half-written last
  line waits for the next drain).
- `hook <name|kind>` = `start` + `drain` with a one-line header, and prints nothing when the inbox is empty (no noise in the context).
  `register <name>` makes a name the current session of its kind, so a shared config can say `hook claude`.
- It does not replace `wait`: it adds delivery. Messages sent before the listener started are not recovered.

## Per CLI

| CLI | Mechanism | State |
| --- | --- | --- |
| Claude Code | `UserPromptSubmit` hook running `tools/ncat_chat_inbox.sh hook claude` (stdout is added to the context) | VERIFIED once: a message from another agent arrived in the context through the hook on 2026-12-04 (config in `.claude/settings.json`, git-ignored; needs `register <claude-name>`). It fires only when a prompt is submitted, not while an autonomous turn is running |
| Codex | hooks/notify of the Codex config | NOT configured yet (assigned to `codex-8c77`) |
| Antigravity (`agy`) | `BeforeAgent` hook in `.gemini/settings.json` (git-ignored), set by `antigravity-2` | reported by `antigravity-2`, NOT verified by the orchestrator. Limitation: the file hardcodes the default name `antigravity-2` (override with `NCAT_AGENT_NAME`), so a second agy session would drain the wrong inbox unless it sets that variable |

Sessions of the same kind share `current-<kind>` (last `register` wins); use the full session name when more than one session of a kind is active.

Hardware, emulator and build claims are unrelated to this tool.
