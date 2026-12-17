#!/usr/bin/env python3
"""Check reading addressed ncat messages from the current Codex history file."""
import json
import os
from pathlib import Path
import subprocess
import tempfile

from ncat_codex_history import find_history_file, messages_after_latest_user


THREAD = "01a24247-4e6e-7b72-a6ac-c3f7bb1101fb"
SESSION = "codex-ff0b"
DELIVERED = "<user17> [claude-5631] [claude-5631 -> codex-ff0b] revisar frame 1200"


def row(kind, payload):
    return json.dumps({"type": kind, "payload": payload}, ensure_ascii=False)


with tempfile.TemporaryDirectory() as tmp:
    history = Path(tmp) / "rollout-test.jsonl"
    lines = [
        row("session_meta", {"id": THREAD, "session_id": THREAD}),
        row("response_item", {"type": "message", "id": "old-user", "role": "user", "content": [{"type": "input_text", "text": "old prompt"}]}),
        row("response_item", {"type": "message", "id": "old-hook", "role": "developer", "content": [{"type": "input_text", "text": f"ncat_chat: novas mensagens para {SESSION}\n{DELIVERED}"}]}),
        row("response_item", {"type": "message", "id": "current-user", "role": "user", "content": [{"type": "input_text", "text": "Leia o recado recebido."}]}),
        row("response_item", {"type": "message", "id": "other-hook", "role": "developer", "content": [{"type": "input_text", "text": "contexto do hook sem ncat"}]}),
        row("response_item", {"type": "message", "id": "current-hook", "role": "developer", "content": [{"type": "input_text", "text": "ncat_chat: novas mensagens para codex-ff0b\n" + DELIVERED + "\n<user18> [claude-5631] [claude-5631 -> codex-1234] outro destino"}]}),
        row("response_item", {"type": "message", "id": "assistant", "role": "assistant", "content": [{"type": "output_text", "text": "resposta"}]}),
    ]
    history.write_text("\n".join(lines) + "\n")

    assert messages_after_latest_user(history, SESSION) == [DELIVERED]

    # A PostToolUse hook can persist the ncat context before its queued wakeup prompt.
    queued = Path(tmp) / "queued.jsonl"
    queued.write_text("\n".join([
        lines[0],
        row("response_item", {"type": "message", "id": "prior-user", "role": "user", "content": [{"type": "input_text", "text": "previous work"}]}),
        row("response_item", {"type": "message", "id": "early-hook", "role": "developer", "content": [{"type": "input_text", "text": f"ncat_chat: novas mensagens para {SESSION}\n{DELIVERED}"}]}),
        row("response_item", {"type": "message", "id": "wake-user", "role": "user", "content": [{"type": "input_text", "text": f"Há uma mensagem no ncat-chat para {SESSION}. Leia o histórico."}]}),
    ]) + "\n")
    assert messages_after_latest_user(queued, SESSION) == [DELIVERED]

    # A hook wrapper may HTML-escape the chat lines; it still returns only addressed messages.
    escaped = Path(tmp) / "escaped.jsonl"
    escaped.write_text("\n".join([
        row("response_item", {"type": "message", "id": "u", "role": "user", "content": [{"type": "input_text", "text": "prompt"}]}),
        row("response_item", {"type": "message", "id": "d", "role": "developer", "content": [{"type": "input_text", "text": f"<hook_prompt>ncat_chat: novas mensagens\n{DELIVERED.replace('<', '&lt;').replace('>', '&gt;')}</hook_prompt>"}]}),
    ]) + "\n")
    assert messages_after_latest_user(escaped, SESSION) == [DELIVERED]

    # Large tool output and an incomplete last record do not hide the previous message.
    growing = Path(tmp) / "growing.jsonl"
    large_output = row("response_item", {"type": "custom_tool_call_output", "output": "x" * 150000})
    growing.write_text("\n".join([
        lines[0],
        lines[3],
        lines[5],
        large_output,
    ]) + "\n{\"type\":")
    assert messages_after_latest_user(growing, SESSION) == [DELIVERED]

    # The resolver matches this thread's rollout file beneath CODEX_HOME.
    root = Path(tmp) / "codex"
    session_dir = root / "sessions" / "2026" / "12" / "07"
    session_dir.mkdir(parents=True)
    rollout = session_dir / f"rollout-test-{THREAD}.jsonl"
    rollout.write_text(lines[0] + "\n")
    assert find_history_file(THREAD, codex_home=root) == rollout

    env = dict(os.environ, CODEX_THREAD_ID=THREAD, CODEX_HISTORY_FILE=str(history))
    cli = subprocess.run(
        ["python3", str(Path(__file__).with_name("ncat_codex_history.py")), "read", SESSION],
        text=True,
        capture_output=True,
        env=env,
        check=True,
    )
    assert cli.stdout.strip() == DELIVERED

print("ncat Codex history checks passed")
