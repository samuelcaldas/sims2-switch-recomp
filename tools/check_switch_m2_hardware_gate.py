#!/usr/bin/env python3
"""Check that ADR 0003 pre-registers the Switch M2 hardware gate (criteria, log fields, PENDING OWNER sections)."""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
ADR = ROOT / 'docs/adr/0003-switch-m2-hardware-gate.md'
PENDING = 'PENDING OWNER'
LOG_FIELDS = ('nro_sha256', 'launch_path', 'applet_type', 'aslr', 'alias',
              'system_resource_total', 'map_physical', 'window_marker', 'committed_bytes')
CRITERIA_KEYWORDS = (
    ('criterion 1', 'inside ASLR and Alias'),
    ('criterion 2', 'overflow, rollback and zero-fill'),
    ('criterion 3', 'without changes to generated code'),
    ('criterion 4', 'three identical runs and a 180 s soak'),
    ('criterion 5', 'restores the pool count'),
    ('criterion 6', 'SIMS2_SWITCH_WINDOW_OK'),
)
PHRASES = (
    ('decision tree', 'Base-address decision tree'),
    ('base pinned', 'WINDOW_BASE'),
    ('base value', '0x2000000000'),
    ('owner approval for other base', 'needs owner approval'),
    ('agent does not run gate', 'The agent does not run the hardware gate'),
    ('probe before self-test', 'probe NRO, then the self-test NRO'),
    ('status', 'spike, not playable'),
)


def section_text(text, heading):
    match = re.search(r'^##+ ' + re.escape(heading) + r'.*?$(.*?)(?=^## |\Z)', text, re.M | re.S)
    if not match:
        sys.exit('missing section: ' + heading)
    return match.group(1)


def require_pending(text, heading):
    heading_line = re.search(r'^##+ ' + re.escape(heading) + r'.*$', text, re.M)
    if not heading_line:
        sys.exit('missing section: ' + heading)
    if PENDING not in heading_line.group(0) + section_text(text, heading):
        sys.exit('section not marked %s: %s' % (PENDING, heading))


def require_all(text, pairs, kind):
    missing = [label for label, needle in pairs if needle not in text]
    if missing:
        sys.exit('missing %s: %s' % (kind, ', '.join(missing)))


def main():
    if not ADR.is_file():
        sys.exit('missing file: %s' % ADR)
    text = ADR.read_text(encoding='utf-8')
    require_all(text, [(name, name) for name in LOG_FIELDS], 'run-log fields')
    require_all(text, CRITERIA_KEYWORDS, 'pass criteria')
    require_all(text, PHRASES, 'required statements')
    require_pending(text, 'Hardware run procedure')
    require_pending(text, 'Result')
    print('switch m2 hardware gate ADR check passed (gate itself is %s, not run)' % PENDING)


if __name__ == '__main__':
    main()
