#!/usr/bin/env python3
"""Translate ncat inbox delivery into each CLI's hook protocol."""
import json
import os
from pathlib import Path
import subprocess
import sys


def main():
    if len(sys.argv) < 3:
        print('usage: ncat_model_hook.py <kind> <event>', file=sys.stderr)
        sys.exit(2)
    kind, event = sys.argv[1:3]
    try:
        # Stdin payload is drained for protocol compatibility; fields like stop_hook_active are intentionally unused.
        json.load(sys.stdin)
    except (ValueError, OSError):
        pass
    name = os.environ.get('NCAT_AGENT_NAME', '').strip() or kind
    inbox = os.environ.get('NCAT_HOOK_INBOX', str(Path(__file__).with_name('ncat_chat_inbox.sh')))
    inbox_dir = Path(os.environ.get('NCAT_INBOX_DIR', f'/tmp/ncat-inbox-{os.getuid()}'))
    mapping = inbox_dir / ('current-' + name)
    if name.isalnum() and mapping.is_file():
        resolved = mapping.read_text().strip()
        if resolved:
            name = resolved
    # These events cannot deliver context: never advance the inbox offset here.
    if event in ('PreModelRequest', 'PostModelRequest', 'BeforeModel', 'AfterModel'):
        subprocess.run([inbox, 'start', name], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=False)
        return
    if event not in ('Stop', 'AfterAgent', 'UserPromptSubmit', 'PostToolUse', 'AfterTool', 'BeforeAgent'):
        return
    try:
        message = subprocess.run([inbox, 'hook', name], capture_output=True, text=True, check=True, timeout=8).stdout.strip()
    except (OSError, subprocess.SubprocessError):
        print('{}')
        return
    if not message:
        print('{}')
        return
    if event in ('Stop', 'AfterAgent'):
        output = {'decision': 'deny' if event == 'AfterAgent' else 'block', 'reason': message}
    elif event in ('UserPromptSubmit', 'PostToolUse', 'AfterTool', 'BeforeAgent'):
        output = {'hookSpecificOutput': {'hookEventName': event, 'additionalContext': message}}
    else:
        return
    print(json.dumps(output, ensure_ascii=False))


if __name__ == '__main__':
    main()
