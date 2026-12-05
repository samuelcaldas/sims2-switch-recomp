#!/usr/bin/env python3
"""Translate ncat inbox delivery into each CLI's hook protocol."""
import json
import os
from pathlib import Path
import subprocess
import sys


PASSIVE_EVENTS = ('PreModelRequest', 'PostModelRequest', 'BeforeModel', 'AfterModel')
DELIVERY_EVENTS = ('Stop', 'AfterAgent', 'UserPromptSubmit', 'PostToolUse', 'AfterTool', 'BeforeAgent')


def _drain_stdin():
    try:
        # Stdin payload is drained for protocol compatibility; fields like stop_hook_active are intentionally unused.
        json.load(sys.stdin)
    except (ValueError, OSError):
        pass


def _resolve_name(kind):
    name = os.environ.get('NCAT_AGENT_NAME', '').strip() or kind
    inbox_dir = Path(os.environ.get('NCAT_INBOX_DIR', f'/tmp/ncat-inbox-{os.getuid()}'))
    mapping = inbox_dir / ('current-' + name)
    if name.isalnum() and mapping.is_file():
        resolved = mapping.read_text().strip()
        if resolved:
            return resolved
    return name


def _format_output(event, message):
    if event in ('Stop', 'AfterAgent'):
        return {'decision': 'deny' if event == 'AfterAgent' else 'block', 'reason': message}
    if event in ('UserPromptSubmit', 'PostToolUse', 'AfterTool', 'BeforeAgent'):
        return {'hookSpecificOutput': {'hookEventName': event, 'additionalContext': message}}
    return None


def _deliver_event(inbox, name, event):
    try:
        message = subprocess.run([inbox, 'hook', name], capture_output=True, text=True, check=True, timeout=8).stdout.strip()
    except (OSError, subprocess.SubprocessError):
        print('{}')
        return
    output = _format_output(event, message) if message else None
    print(json.dumps(output, ensure_ascii=False) if output else '{}')


def main():
    if len(sys.argv) < 3:
        print('usage: ncat_model_hook.py <kind> <event>', file=sys.stderr)
        sys.exit(2)
    kind, event = sys.argv[1:3]
    _drain_stdin()
    name = _resolve_name(kind)
    inbox = os.environ.get('NCAT_HOOK_INBOX', str(Path(__file__).with_name('ncat_chat_inbox.sh')))
    if event in PASSIVE_EVENTS:
        subprocess.run([inbox, 'start', name], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=False)
        return
    if event in DELIVERY_EVENTS:
        _deliver_event(inbox, name, event)


if __name__ == '__main__':
    main()
