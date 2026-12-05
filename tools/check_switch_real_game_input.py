"""Check the real M3 game's frame input, script, audio and keyboard seams."""
from pathlib import Path
import build_switch_runtime

ROOT = Path(__file__).resolve().parents[1]


def require(path, *needles):
    source = (ROOT / path).read_text()
    missing = [needle for needle in needles if needle not in source]
    if missing:
        raise SystemExit("%s missing: %s" % (path, ", ".join(missing)))
    return source


device = require("android/host/d3d9_device.c", "switch_game_input_frame();",
                 "#if VOID_PLATFORM_IS_SWITCH && defined(VOID_SWITCH_M3_GAME_INPUT)")
if "-DVOID_SWITCH_M3_GAME_INPUT" not in build_switch_runtime.flags_for(ROOT / "android/host/d3d9_device.c"):
    raise SystemExit("M3 runtime sweep must enable the actual game input present hook")
present = device[device.index("void d3d_present("):device.index("COM_METHOD(dev, Present")]
if present.index("switch_game_input_frame();") > present.index("d3d_rt_frame_queued();"):
    raise SystemExit("Switch input must update on the game thread before queuing Present")

require("switch/m3/src/main.c", "switch_game_input_start(&config)", "switch_game_input_stop()")
require("switch/host/game_input.c", '#include "input.h"', "input_applet_read_frame", "input_script_frame")
require("switch/host/input_world.c", "s2_touch_context", "s2_touch_world_targets")
require("switch/host/game_input.c", "pointer_acceleration", "profiles[frame.mode].touch")
require("switch/host/runtime_input_port_host.c", "runtime_input_touch_event_count", "count_touch_event(); s2_touch_camera_contact")
require("switch/Makefile", "host/game_input.c", "host/input_applet.c", "host/runtime_input_port_host.c")
require("switch/audio/runtime_audio.c", "SIMS2_SWITCH_AUDIO_CALL", 'report_call("open"',
        'report_call("region"', 'report_call("commit"', "format=s16 buffer_frames=%u")
require("switch/launcher/startup_libnx.c", "source=%s", "content=%s", "defaults_written=%u")
require("switch/app_probe/keyboard/main.c", "text_input_scripted_interface", "input.txt")
require("tools/write_switch_input_fixture.py", "text=scripted-answer", "input_script = true")
print("Real M3 input, audio call reporting and scripted keyboard checks passed")
