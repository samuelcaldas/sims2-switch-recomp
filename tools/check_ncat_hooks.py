#!/usr/bin/env python3
"""Check event-specific inbox hook output without depending on a running chat."""
import json
import os
from pathlib import Path
import subprocess
import tempfile

SCRIPT = Path(__file__).with_name('ncat_model_hook.py')

def run(event, inbox, request=None, kind='codex'):
    env = dict(os.environ, NCAT_HOOK_INBOX=str(inbox), NCAT_AGENT_NAME=kind + '-abcd')
    p = subprocess.run(['python3', str(SCRIPT), kind, event], input=json.dumps(request or {}), text=True, capture_output=True, env=env, check=True)
    return json.loads(p.stdout or '{}')

with tempfile.TemporaryDirectory() as tmp:
    inbox = Path(tmp) / 'inbox'
    inbox.write_text('#!/bin/sh\ncase "$1" in hook) echo message;; esac\n')
    inbox.chmod(0o755)
    for kind in ('codex', 'claude'):
        out = run('PostToolUse', inbox, kind=kind)
        assert out['hookSpecificOutput']['additionalContext'] == 'message'
        assert out['hookSpecificOutput']['hookEventName'] == 'PostToolUse'
        assert run('Stop', inbox, kind=kind)['decision'] == 'block'
    assert run('BeforeModel', inbox, kind='gemini') == {}
    assert run('AfterTool', inbox, kind='gemini')['hookSpecificOutput']['additionalContext'] == 'message'
    assert run('AfterAgent', inbox, kind='gemini')['decision'] == 'deny'
    assert run('PreModelRequest', inbox) == {}
    assert run('AfterModel', inbox, kind='gemini') == {}
print('ncat hook output checks passed')
