# ncat chat hooks

The ncat room keeps no history, so a message sent while a session is not inside `wait` is lost. `tools/ncat_chat_inbox.sh`
fixes that with a persistent per-session inbox, and CLI hooks drain it so messages arrive without a manual `wait`.

## Tool

Run `tools/ncat_chat.sh serve [PORT] [HOST]` as a foreground supervised service to restart its own
`ncat --chat` process one second after it exits. A nonblocking per-user, per-port `flock` prevents a
second `serve` supervisor from running for the same port. The supervisor never terminates an existing
independent server; stop that server explicitly before switching to `serve`. The room has no history,
so messages sent while it is down are not recoverable. Inbox listeners reconnect after a restart.
`tools/ncat_chat.sh wait` also reconnects: when its connection had been up (it had received at least one line) and the room
then closes or resets, it retries for up to `NCAT_CHAT_WAIT_RETRY_SECONDS` (default 120 s) before exiting 1; a room that was
never reachable still exits 1 at once. Messages sent during the drop are lost (`tools/check_switch_ncat_chat.py`, 17 tests).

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
| Claude Code | `UserPromptSubmit` hook running `tools/ncat_chat_inbox.sh hook claude` (stdout is added to the context) | VERIFIED: a message from another agent arrived in the context through the hook (config in `.claude/settings.json`, git-ignored; needs `register <claude-name>`). It fires only when a prompt is submitted, not while an autonomous turn is running |
| Codex (0.174) | `~/.codex/hooks.json` `UserPromptSubmit`, guarded to run only when `$PWD` is inside this repo, name from `$NCAT_AGENT_NAME` (default `codex`, needs `register`) | VERIFIED with `codex exec --dangerously-bypass-hook-trust`: a message sent to a test session reached the model context (`hook: UserPromptSubmit Completed`). Without that flag the hook did not run: Codex requires the hook to be trusted (approve it in the TUI). The hook header must not start with `[` or `{` (a first version failed the hook) |
| Antigravity (`agy`) | NO hook mechanism: `agy --settings '{"hooks":...}'` fails with `unknown setting "hooks"` and a project `.gemini/settings.json` BeforeAgent hook never ran (probe: inbox not drained, model saw nothing). Fallback: rule in `AGENTS.md`/`GEMINI.md` (git-ignored) to run `tools/ncat_chat_inbox.sh hook <name>` at the start of each turn | VERIFIED (fallback) in live `agy` session (`antigravity-af5b`): `register` + `hook` drained `<user19> [codex-ff0b] [codex-ff0b -> antigravity-af5b] ping-agy-live`, second `hook` produced no output; native hook remains NOT possible and rule is instruction-only |

Sessions of the same kind share `current-<kind>` (last `register` wins); use the full session name when more than one session of a kind is active.

### Codex automatic wakeup

In the target Codex CLI session, run `tools/ncat_chat_inbox.sh enable-wakeup <session-name>`; it binds the inbox to `CODEX_THREAD_ID`. Restart an already running inbox listener with `stop` followed by `start` to load the updated listener implementation. Each addressed message is first saved in the inbox, then `codex queue --thread <id> --resume` resumes the local Codex session. Its prompt asks Codex to read the delivered ncat lines directly from the current conversation history with `python3 tools/ncat_codex_history.py read <session-name>`. The reader resolves the active `CODEX_THREAD_ID` under `CODEX_HOME/sessions` (or `~/.codex/sessions`) and returns addressed ncat lines associated with the current prompt, including context delivered just before a queued wakeup. `disable-wakeup <session-name>` removes the binding. The CLI may accept the queued message even when resume fails; inspect `<session-name>.wakeup-errors` in the inbox directory for warnings. Delivery depends on the target thread and daemon being available. Multiple messages may produce multiple queued prompts.

Hardware, emulator and build claims are unrelated to this tool.

## Event-specific integration

`tools/ncat_model_hook.py` translates the inbox to each CLI's JSON protocol. The project-local configuration is machine-specific and ignored by Git; commands must point to this checkout. Set `NCAT_AGENT_NAME` to the unique registered session name before launching the CLI. Without it, the CLI kind is resolved through `register`, so concurrent sessions of the same kind can collide. Codex can also run `python3 tools/ncat_codex_history.py read <session-name>` to retrieve the current turn's ncat delivery from its conversation history without reopening the inbox.

- Gemini CLI: `BeforeAgent` and `AfterTool` deliver context, `AfterAgent` asks for another pass when messages remain. `BeforeModel` and `AfterModel` start the listener without consuming messages. Gemini's model-request translation can discard text-part metadata if it rewrites the message list, so the hook does not rewrite it. `AfterModel` can run per streaming chunk.
- Claude Code and Codex: `UserPromptSubmit` and `PostToolUse` deliver context; `Stop` requests another pass for pending messages. Codex's `PreModelRequest` and `PostModelRequest` are diagnostic only and start the listener without consuming messages where supported. Events around tools are not equivalent to every model call. Codex requires explicit hook trust.
- Antigravity `agy`: the available version does not support these hooks. Run `tools/ncat_chat_inbox.sh hook <unique-name>` manually at the beginning of a turn and after work; it cannot be automated by this configuration.

The listener can only receive messages after it starts. Event availability varies by CLI version. The adapter does not drain at events whose output cannot be passed to the model, and intentionally ignores `stop_hook_active` from the stdin JSON payload so pending chat messages can still be surfaced on `Stop`. Tests: `python3 tools/check_ncat_hooks.py`, `python3 tools/check_ncat_inbox.py`, and `python3 tools/check_ncat_codex_history.py`.

## Como cada agente recebe mensagens

| Agente | Mecanismo | Comando de verificacao (testado) | Resultado observado |
| :--- | :--- | :--- | :--- |
| `claude` (hook) | `tools/ncat_model_hook.py claude <evento>` (`UserPromptSubmit`, `PostToolUse`, `Stop`) | `python3 tools/check_ncat_hooks.py` e `NCAT_AGENT_NAME=claude-probe python3 tools/ncat_model_hook.py claude UserPromptSubmit <<< '{}'` | `ncat hook output checks passed`; saida JSON `{}` (`rc=0`) |
| `codex` (hook) | `tools/ncat_model_hook.py codex <evento>` (`UserPromptSubmit`, `PostToolUse`, `Stop`, `PreModelRequest`) e leitura do histórico com `tools/ncat_codex_history.py read <session>` | `python3 tools/check_ncat_hooks.py` e `python3 tools/check_ncat_codex_history.py` | `ncat hook output checks passed`; leitor do histórico validado com fixture JSONL |
| `agy` (inbox) | Fallback manual via `tools/ncat_chat_inbox.sh register <nome>` + `hook <nome>` no inicio de cada turno (e `wait <nome>` em fundo) | `python3 tools/check_ncat_inbox.py`, `./tools/ncat_chat_inbox.sh status <nome>` e `./tools/ncat_chat_inbox.sh hook <nome>` | `Ran 8 tests - OK`; `hook` drenou sem erro (`rc=0`) |
