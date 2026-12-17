#!/usr/bin/env python3
"""Read ncat hook messages recorded in the active Codex conversation history."""
import argparse
import json
import os
from pathlib import Path
import re
import sys
from typing import Iterator


THREAD_ID = re.compile(r"^[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}$", re.IGNORECASE)
CHAT_LINE = re.compile(r"^\s*<[^>\r\n]+>\s+\[[^\]\r\n]+\]\s+\[(?P<route>[^\]\r\n]+)\]\s*(?P<message>.*)$")
SESSION_SUFFIX = re.compile(r"-[0-9a-f]{4}$", re.IGNORECASE)
CHUNK_SIZE = 64 * 1024


def _thread_kind(session: str) -> str:
    return SESSION_SUFFIX.sub("", session)


def _identity_matches(path: Path, thread_id: str) -> bool:
    try:
        with path.open("rb") as source:
            for _ in range(8):
                raw = source.readline()
                if not raw:
                    break
                try:
                    row = json.loads(raw)
                except (UnicodeDecodeError, json.JSONDecodeError):
                    continue
                if not isinstance(row, dict):
                    continue
                if row.get("type") == "session_meta":
                    payload = row.get("payload", {})
                    if not isinstance(payload, dict):
                        return False
                    identities = (payload.get("id"), payload.get("session_id"), payload.get("thread_id"))
                    return thread_id in identities
    except OSError:
        return False
    return False


def find_history_file(thread_id: str, codex_home: Path | None = None) -> Path:
    """Resolve the rollout JSONL belonging to CODEX_THREAD_ID."""
    if not THREAD_ID.fullmatch(thread_id):
        raise ValueError("CODEX_THREAD_ID must be a UUID")

    override = os.environ.get("CODEX_HISTORY_FILE")
    if override:
        path = Path(override).expanduser()
        if not path.is_file():
            raise FileNotFoundError(f"Codex history file not found: {path}")
        if not _identity_matches(path, thread_id):
            raise ValueError("Codex history file does not belong to CODEX_THREAD_ID")
        return path

    home = codex_home or Path(os.environ.get("CODEX_HOME", Path.home() / ".codex")).expanduser()
    sessions = home / "sessions"
    matches = list(sessions.rglob(f"rollout-*-{thread_id}.jsonl")) if sessions.is_dir() else []
    matches = [path for path in matches if path.is_file() and _identity_matches(path, thread_id)]
    if not matches:
        raise FileNotFoundError(f"no Codex history found for thread {thread_id}")
    if len(matches) > 1:
        raise RuntimeError(f"multiple Codex history files found for thread {thread_id}")
    return matches[0]


def _reverse_lines(path: Path) -> Iterator[bytes]:
    """Yield complete JSONL records from newest to oldest without loading the file."""
    with path.open("rb") as source:
        source.seek(0, os.SEEK_END)
        position = source.tell()
        remainder = b""
        while position > 0:
            start = max(0, position - CHUNK_SIZE)
            source.seek(start)
            block = source.read(position - start) + remainder
            position = start
            lines = block.split(b"\n")
            if position > 0:
                remainder = lines.pop(0)
            else:
                remainder = b""
            for raw in reversed(lines):
                if raw.strip():
                    yield raw
        if remainder.strip():
            yield remainder


def _content_text(content) -> str:
    if isinstance(content, str):
        return content
    if not isinstance(content, list):
        return ""
    parts = []
    for item in content:
        if isinstance(item, dict) and item.get("type") in ("input_text", "text", "output_text"):
            text = item.get("text")
            if isinstance(text, str):
                parts.append(text)
    return "\n".join(parts)


def _extract_chat_lines(text: str, session: str) -> list[str]:
    lines = text.splitlines()
    marker_index = next((i for i, line in enumerate(lines) if "ncat_chat:" in line.lower()), None)
    if marker_index is None:
        return []

    kind = _thread_kind(session)
    result = []
    for line in lines[marker_index + 1:]:
        line = re.sub(r"^(\s*)&lt;([^&\r\n]+)&gt;", r"\1<\2>", line)
        line = re.sub(r"^(\s*<[^>]+>\s+\[[^\]]+\]\s+\[[^\]]*)-&gt;([^\]]*\])", r"\1->\2", line)
        match = CHAT_LINE.match(line)
        if not match:
            if result or line.strip().startswith("</hook_prompt>"):
                break
            continue
        sender, separator, recipients_text = match.group("route").partition("->")
        if not separator:
            continue
        sender = sender.strip()
        recipients = {part.strip() for part in recipients_text.split(",")}
        if sender == session or not recipients.intersection({session, kind, "all"}):
            continue
        result.append(re.sub(r"\s*</hook_prompt>\s*$", "", line.strip()))
    return result


def messages_after_latest_user(path: Path, session: str) -> list[str]:
    """Return addressed ncat lines in the current turn's user/developer history."""
    developer_texts = []
    user_text = ""
    seen_current_user = False
    wakeup_prompt = False
    for raw in _reverse_lines(path):
        try:
            row = json.loads(raw)
        except (UnicodeDecodeError, json.JSONDecodeError):
            continue
        if not isinstance(row, dict):
            continue
        if row.get("type") != "response_item":
            continue
        payload = row.get("payload", {})
        if not isinstance(payload, dict):
            continue
        if payload.get("type") != "message":
            continue
        role = payload.get("role")
        if role == "developer":
            developer_texts.append(_content_text(payload.get("content")))
        elif role == "user":
            text = _content_text(payload.get("content"))
            if not seen_current_user:
                user_text = text
                seen_current_user = True
                wakeup_prompt = f"há uma mensagem no ncat-chat para {session}" in text.casefold()
                if not wakeup_prompt:
                    break
            else:
                break

    if not seen_current_user:
        return []
    result = _extract_chat_lines(user_text, session)
    for text in reversed(developer_texts):
        result.extend(_extract_chat_lines(text, session))
    return result


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    subparsers = parser.add_subparsers(dest="command", required=True)
    read_parser = subparsers.add_parser("read", help="read this turn's addressed ncat messages")
    read_parser.add_argument("session", help="registered Codex session name, for example codex-ff0b")
    args = parser.parse_args(argv)
    if not re.fullmatch(r"[A-Za-z0-9_-]+", args.session):
        print("error: invalid session name", file=sys.stderr)
        return 2

    thread_id = os.environ.get("CODEX_THREAD_ID", "").strip()
    if not thread_id:
        print("error: CODEX_THREAD_ID is not set", file=sys.stderr)
        return 2
    try:
        history = find_history_file(thread_id)
        messages = messages_after_latest_user(history, args.session)
    except (OSError, ValueError, RuntimeError) as error:
        print(f"error: {error}", file=sys.stderr)
        return 2
    if messages:
        print("\n".join(messages))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
