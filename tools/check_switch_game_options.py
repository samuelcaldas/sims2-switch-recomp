"""Static wiring check: [game] audio_cubic and cas_layout reach the game as PORT_OPTION_* variables on Switch.

Purpose: upstream 0.5.1-dev made the cubic audio kernel and the Create-a-Sim pane moves opt-in through
PORT_OPTION_AUDIO_CUBIC and PORT_OPTION_CAS_LAYOUT, and nothing in switch/ exported either. The owner decided on
2026-12-11: linear audio stays the Switch default with an ini key for the cubic kernel, and the pane moves are on again
(with an off switch). The parser and the defaults are tested by switch/tests/launcher.c (tools/check_switch_launcher.py);
this script checks the parts only the link can use: the launcher exports both variables from the config, the game still
reads them under those names, the default ini lists the keys with the right defaults, the parser ids do not collide
and the packager can switch both keys.
Inputs: none. Env: none. Output: one line on stdout (OK or FAIL) and the exit status.
Example: python3 tools/check_switch_game_options.py
Whether the cubic kernel sounds or costs differently on the console, and how Create-a-Sim looks at 16:9 there, are UNVERIFIED.
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import package_switch_sdcard as packager  # noqa: E402

LAUNCHER = "switch/launcher/"
CHECKS = (
    (LAUNCHER + "ini_parse.h", r"bool audio_cubic;.*bool cas_layout;", "launcher_config needs the audio_cubic and cas_layout flags"),
    (LAUNCHER + "ini_parse.c", r"\.cas_layout = true", "launcher_config_defaults must leave the pane moves on"),
    (LAUNCHER + "ini_parse.c", r"\[game\]\\nedition = EP9\\nlanguage = system\\ndata = folder\\naudio_cubic = false\\ncas_layout = true\\n",
     "the default ini must list audio_cubic = false and cas_layout = true under [game]"),
    (LAUNCHER + "ini_values.c", r'"audio_cubic"\)\)\s*return \(struct ini_assignment\)\{GAME_ID_AUDIO_CUBIC, boolean\(value, &config->audio_cubic\)\}',
     "[game] audio_cubic must be parsed as a boolean with its own assignment id"),
    (LAUNCHER + "ini_values.c", r'"cas_layout"\)\)\s*return \(struct ini_assignment\)\{GAME_ID_CAS_LAYOUT, boolean\(value, &config->cas_layout\)\}',
     "[game] cas_layout must be parsed as a boolean with its own assignment id"),
    (LAUNCHER + "apply_settings_libnx.c", r'set_integer\("PORT_OPTION_AUDIO_CUBIC",\s*config->audio_cubic\)',
     "the launcher must export PORT_OPTION_AUDIO_CUBIC"),
    (LAUNCHER + "apply_settings_libnx.c", r'set_integer\("PORT_OPTION_CAS_LAYOUT",\s*config->cas_layout\)',
     "the launcher must export PORT_OPTION_CAS_LAYOUT"),
    ("android/host/sims2_audio.c", r'getenv\("PORT_OPTION_AUDIO_CUBIC"\)[^}]*cubic\[0\] == \'1\' && cubic\[1\] == \'\\0\'',
     "the game must still read PORT_OPTION_AUDIO_CUBIC and take only the value 1"),
    ("android/host/sims2_cas_layout.c", r'getenv\("PORT_OPTION_CAS_LAYOUT"\);\s*if \(!qa_layout \|\| qa_layout\[0\]!=\'1\' \|\| qa_layout\[1\]\) return;',
     "the game must still read PORT_OPTION_CAS_LAYOUT and take only the value 1"),
)


def check_assignment_ids():
    """The 64-bit seen set has one bit per assignment id: the two new ids must be free ones."""
    source = (ROOT / LAUNCHER / "ini_values.c").read_text(encoding="utf-8")
    ids = {name: int(value) for name, value in re.findall(r"(GAME_ID_[A-Z_]+)\s*=\s*(\d+)", source)}
    offset = int(re.search(r"PROFILE_ID_OFFSET\s*=\s*(\d+)", source).group(1))
    stride = int(re.search(r"PROFILE_ID_STRIDE\s*=\s*(\d+)", source).group(1))
    first_free = offset + 2 * stride
    for name in ("GAME_ID_AUDIO_CUBIC", "GAME_ID_CAS_LAYOUT"):
        if name not in ids or not first_free <= ids[name] < 64:
            return "%s must be an id between %d (past both mode profiles) and 63" % (name, first_free)
    if len(set(ids.values())) != len(ids):
        return "GAME_ID_* values must be distinct"
    return None


def check_packager():
    base = packager.default_ini_text()
    for assignment, was, now in (("game.audio_cubic=true", "audio_cubic = false", "audio_cubic = true"),
                                 ("game.cas_layout=false", "cas_layout = true", "cas_layout = false")):
        staged = packager.apply_ini_settings(base, [assignment])
        if staged != base.replace(was, now):
            return "--ini-set %s must change that key and nothing else" % assignment
    return None


def main() -> int:
    for relative, pattern, message in CHECKS:
        text = (ROOT / relative).read_text(encoding="utf-8")
        if not re.search(pattern, text, re.S):
            print("FAIL: %s: %s" % (relative, message))
            return 1
    for failure in (check_assignment_ids(), check_packager()):
        if failure:
            print("FAIL: " + failure)
            return 1
    print("OK: audio_cubic and cas_layout wiring")
    return 0


if __name__ == "__main__":
    sys.exit(main())
