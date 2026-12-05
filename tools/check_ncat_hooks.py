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

    strict_inbox = Path(tmp) / 'strict_inbox'
    strict_inbox.write_text('#!/bin/sh\n[ -n "$2" ] || exit 1\ncase "$1" in hook) echo "msg:$2";; esac\n')
    strict_inbox.chmod(0o755)

    # Empty NCAT_AGENT_NAME must fall back to kind instead of passing "".
    env_empty_name = dict(os.environ, NCAT_HOOK_INBOX=str(strict_inbox), NCAT_INBOX_DIR=tmp, NCAT_AGENT_NAME='')
    p = subprocess.run(['python3', str(SCRIPT), 'codex', 'UserPromptSubmit'], input='{}', text=True, capture_output=True, env=env_empty_name, check=True)
    assert json.loads(p.stdout)['hookSpecificOutput']['additionalContext'] == 'msg:codex'

    # Empty current-<kind> mapping file must fall back to kind instead of passing "".
    (Path(tmp) / 'current-codex').write_text('   \n')
    env_empty_map = {k: v for k, v in os.environ.items() if k != 'NCAT_AGENT_NAME'}
    env_empty_map.update(NCAT_HOOK_INBOX=str(strict_inbox), NCAT_INBOX_DIR=tmp)
    p = subprocess.run(['python3', str(SCRIPT), 'codex', 'UserPromptSubmit'], input='{}', text=True, capture_output=True, env=env_empty_map, check=True)
    assert json.loads(p.stdout)['hookSpecificOutput']['additionalContext'] == 'msg:codex'

    # Missing CLI arguments must exit non-zero with a clear usage message (no traceback).
    for bad_args in ([], ['codex']):
        p = subprocess.run(['python3', str(SCRIPT), *bad_args], input='{}', text=True, capture_output=True)
        assert p.returncode != 0
        assert 'usage:' in p.stderr.lower()
        assert 'Traceback' not in p.stderr
print('ncat hook output checks passed')
