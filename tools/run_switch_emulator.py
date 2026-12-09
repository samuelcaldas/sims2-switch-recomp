"""Boot a Switch NRO in the Ryujinx container and wait for the boot marker.

Exit codes: 0 marker seen (and soak passed), 2 invalid input, 3 timeout, 4 emulator ended without marker or during soak.
The keys directory is mounted read-only; key contents are never read or printed here.

--sdmc DIR (optional) mounts an owner directory read-only as the emulated SD card game folder. Layout:
DIR/EP9/TSBin/Sims2EP9.exe and DIR/EP9/TSBin/ijl15.dll. Create it by hand, never inside git unless
ignored (for example under the git-ignored tmp/): mkdir -p DIR/EP9/TSBin and hard-link
original/Sims2EP9.exe and original/ijl15.dll into it (`ln`, same filesystem; on EXDEV use a private
copy; a symlink would dangle in the container). Files must be readable by the container's non-root
user. Only stat checks are done on these files; they are never opened or read here.

--zip FILE (optional, needs --sdmc) mounts a stored game ZIP read-only; the NRO sees it as
sdmc:/switch/sims2/game.zip and reads it through DIR/game.zmi (tools/build_switch_zip_index.py), so the
game data is never extracted. Stat checks only, as for --sdmc.
"""
import argparse
from switch_emulator_zip import validate_game_zip
import os
import queue
import re
import subprocess
import sys
import threading
import time
import uuid
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from switch_toolchain import DEFAULT_CONTEXT, require_docker  # noqa: E402

BOOT_MARKER = "SIMS2_SWITCH_BOOT_OK"
DEFAULT_IMAGE = "sims2-switch-emulator"
KEYS_FILE = "prod.keys"
EXIT_OK = 0
EXIT_INVALID_INPUT = 2
EXIT_TIMEOUT = 3
EXIT_NO_MARKER = 4
POLL_SECONDS = 1
REPO_ROOT = Path(__file__).resolve().parent.parent
SDMC_REQUIRED = ("EP9/TSBin/Sims2EP9.exe", "EP9/TSBin/ijl15.dll")
SDMC_MOUNT = "/sdmc-game"
SDCARD_SIMS2 = "/tmp/ryu/sdcard/switch/sims2"
ZIP_MOUNT = "/sdmc-zip/game.zip"
ZIP_INDEX = "game.zmi"
SDMC_CONFIG = ("sims2.ini", "input.txt")
SCRIPT_ZIP = "ln -sfn %s %s/game.zip; " % (ZIP_MOUNT, SDCARD_SIMS2)
SCRIPT_HEAD = (
    "set -eu; mkdir -p /tmp/ryu/system; cd /tmp/ryu; "  # Ryujinx logs to the relative path Ryujinx/Logs
    "ln -sfn /keys/prod.keys /tmp/ryu/system/prod.keys; "
    "cp /work/app.nro /tmp/app.nro; "  # Ryujinx opens the NRO read-write
)
SCRIPT_SDMC = (
    "mkdir -p %s/userdata %s/images; ln -sfn %s %s/game; "
    % (SDCARD_SIMS2, SDCARD_SIMS2, SDMC_MOUNT, SDCARD_SIMS2)
)
SCRIPT_CONFIG = "".join(
    "if [ -f %s/%s ]; then cp %s/%s %s/%s; fi; "
    % (SDMC_MOUNT, name, SDMC_MOUNT, name, SDCARD_SIMS2, name) for name in SDMC_CONFIG
)
# The launcher log rolls (switch/launcher/file_log.c): .old.txt is the segment before the current one, and the
# previous run's pair carries .prev. Oldest first within a run.
LAUNCHER_LOG_FILES = ("sims2-log.old.txt", "sims2-log.txt", "sims2-log.prev.old.txt", "sims2-log.prev.txt")
SCRIPT_SDMC_DUMP = (
    "dump_sdmc() { "
    "if [ -d %s ]; then "
    "echo '=== SDMC ls BEGIN ==='; ls -la %s | head -n 50; echo '=== SDMC ls END ==='; "
    "for f in %s; do "
    "if [ -f %s/$f ]; then echo \"=== SDMC $f BEGIN ===\"; head -c 65536 %s/$f; echo \"\"; echo \"=== SDMC $f END ===\"; fi; "
    "done; fi; }; "
    "trap dump_sdmc EXIT TERM INT; "
    % (SDCARD_SIMS2, SDCARD_SIMS2, " ".join(LAUNCHER_LOG_FILES), SDCARD_SIMS2, SDCARD_SIMS2)
)
SCRIPT_TAIL = (
    "Xvfb :99 -screen 0 1280x720x24 >/dev/null 2>&1 & sleep 1; "
    "DISPLAY=:99 Ryujinx --root-data-dir /tmp/ryu "
    "--memory-manager-mode SoftwarePageTable --graphics-backend OpenGl /tmp/app.nro"
)
EMULATOR_SCRIPT = SCRIPT_HEAD + SCRIPT_TAIL
GIT_IGNORED = 0
GIT_NOT_IGNORED = 1


def emulator_script(with_sdmc: bool, with_zip: bool = False, with_sdcard_dir: bool = False, fbdir: str | None = None) -> str:
    """Shell script run in the container; with sdmc it prepares the emulated SD card folders first."""
    sd_link = "mkdir -p /tmp/ryu; ln -sfn /sdcard-host /tmp/ryu/sdcard; " if with_sdcard_dir else ""
    fb_setup = ("mkdir -p %s; " % fbdir) if fbdir else ""
    xvfb = "Xvfb :99 -screen 0 1280x720x24%s >/dev/null 2>&1 & sleep 1; " % ((" -fbdir " + fbdir) if fbdir else "")
    ryu = "DISPLAY=:99 Ryujinx --root-data-dir /tmp/ryu --memory-manager-mode SoftwarePageTable --graphics-backend OpenGl /tmp/app.nro"
    return SCRIPT_HEAD + sd_link + ((SCRIPT_SDMC + SCRIPT_CONFIG) if with_sdmc else "") + (SCRIPT_ZIP if with_zip else "") + fb_setup + xvfb + ryu


def validate_screenshot(path: Path, repo_root: Path) -> None:
    """Raise ValueError unless screenshot path resolves inside repo_root/.playwright-mcp."""
    allowed = (repo_root / ".playwright-mcp").resolve()
    resolved = path.resolve()
    if allowed not in resolved.parents:
        raise ValueError("--screenshot must be inside %s: %s" % (allowed, path))


def convert_screenshot(fb_dir: Path, screenshot_path: Path) -> bool:
    """Convert Xvfb_screen0 (XWD) to PNG at screenshot_path if present; return True if converted."""
    xwd = fb_dir / "Xvfb_screen0"
    if not xwd.is_file():
        return False
    screenshot_path.parent.mkdir(parents=True, exist_ok=True)
    subprocess.run(["convert", "xwd:" + str(xwd), str(screenshot_path)], check=False)
    return True


def save_screenshot(fb_dir: Path, screenshot_path: Path, capture: bool = True) -> None:
    """Optionally convert Xvfb_screen0 (XWD) to PNG at screenshot_path, then clean fb_dir."""
    import shutil
    if capture:
        convert_screenshot(fb_dir, screenshot_path)
    shutil.rmtree(fb_dir, ignore_errors=True)


def is_git_ignored(path: Path, repo_root: Path) -> bool:
    """True when git check-ignore says path is ignored; ValueError if git cannot answer."""
    result = subprocess.run(["git", "-C", str(repo_root), "check-ignore", "-q", str(path)],
                            capture_output=True)
    if result.returncode not in (GIT_IGNORED, GIT_NOT_IGNORED):
        raise ValueError("git check-ignore failed for %s" % path)
    return result.returncode == GIT_IGNORED


def is_inside(path: Path, root: Path) -> bool:
    return root.resolve() in path.resolve().parents or path.resolve() == root.resolve()


def validate_sdmc(directory: Path, repo_root: Path) -> None:
    """Raise ValueError unless directory holds the required game files (stat only, no reads)."""
    if not directory.is_dir():
        raise ValueError("sdmc directory not found: %s" % directory)
    for relative in SDMC_REQUIRED:
        entry = directory / relative
        if entry.is_symlink() or not entry.is_file():
            raise ValueError("sdmc needs a regular, non-symlink file: %s" % relative)
    for name in SDMC_CONFIG:
        entry = directory / name
        if entry.is_symlink() or (entry.exists() and not entry.is_file()):
            raise ValueError("optional SD file must be regular and non-symlink: %s" % name)
    if is_inside(directory, repo_root) and not is_git_ignored(directory, repo_root):
        raise ValueError("sdmc directory is inside the repo and not git-ignored: %s" % directory)


def validate_zip(archive: Path, sdmc: Path) -> None:
    """Raise ValueError unless archive is a regular non-symlink file and sdmc holds its index (stat only)."""
    if archive.is_symlink() or not archive.is_file():
        raise ValueError("zip needs a regular, non-symlink file: %s" % archive)
    index = sdmc / ZIP_INDEX
    if index.is_symlink() or not index.is_file():
        raise ValueError("zip needs its index %s in the sdmc directory (tools/build_switch_zip_index.py)" % ZIP_INDEX)


def validate_inputs(nro: Path, keys: Path, timeout: int) -> None:
    """Raise ValueError unless the NRO, KEYS/prod.keys and a positive timeout are usable."""
    if timeout <= 0:
        raise ValueError("timeout must be positive, got %d" % timeout)
    if not nro.is_file():
        raise ValueError("NRO not found: %s" % nro)
    if not keys.is_dir():
        raise ValueError("keys directory not found: %s" % keys)
    prod_keys = keys / KEYS_FILE
    if not prod_keys.is_file():
        raise ValueError("%s missing in keys directory %s" % (KEYS_FILE, keys))
    if not os.access(prod_keys, os.R_OK):
        raise ValueError("%s is not readable: %s" % (KEYS_FILE, prod_keys))


EMULATOR_COMPOSE = REPO_ROOT / "docker" / "switch" / "emulator" / "compose.yml"


def docker_command(context, image, name, nro, keys, sdmc=None, archive=None):
    mounts = ["-v", "%s:/work/app.nro:ro" % nro.resolve(), "-v", "%s:/keys:ro" % keys.resolve()]
    if sdmc is not None:
        mounts += ["-v", "%s:%s:ro" % (sdmc.resolve(), SDMC_MOUNT)]
    if archive is not None:
        mounts += ["-v", "%s:%s:ro" % (archive.resolve(), ZIP_MOUNT)]
    return ["docker", "--context", context, "compose", "-f", str(EMULATOR_COMPOSE),
            "run", "--rm", "--no-deps", "--name", name,
            *mounts, "emulator", emulator_script(sdmc is not None, archive is not None)]


HEARTBEAT_PREFIX = "SIMS2_SWITCH_HEARTBEAT"
SOAK_PASS_RATIO = 0.9
JOIN_SECONDS = 2
LOG_ROOT = Path("/tmp")
EOF = object()
TIMEOUT = object()


def is_allowed_log_path(path: Path) -> bool:
    """True when the log file resolves to a location under /tmp."""
    return LOG_ROOT in Path(os.path.abspath(path)).parents


HEARTBEAT_LINE = re.compile(r"(?:^|OutputDebugString: )" + HEARTBEAT_PREFIX + r" \d+\s*$")


def count_heartbeats(lines) -> int:
    """Count heartbeat lines: bare, or as Ryujinx prints them (`... OutputDebugString: <line>`)."""
    return sum(1 for line in lines if HEARTBEAT_LINE.search(line))


class ThreadLineSource:
    """LineSource backed by a reader thread feeding a queue; optionally tees lines to a log."""

    def __init__(self, stream, log=None):
        self.lines = queue.Queue()
        self.thread = threading.Thread(target=self.pump, args=(stream, log), daemon=True)
        self.thread.start()

    def pump(self, stream, log):
        for line in stream:
            self.lines.put(line)
            if log is not None:
                log.write(line)
                log.flush()
        self.lines.put(EOF)

    def next_line(self, wait_seconds):
        try:
            return self.lines.get(timeout=max(wait_seconds, 0))
        except queue.Empty:
            return TIMEOUT

    def close(self):
        self.thread.join(JOIN_SECONDS)


def wait_for_marker(source, timeout, marker, clock, on_line=None):
    """Return None once the marker line is read, else EXIT_NO_MARKER or EXIT_TIMEOUT."""
    deadline = clock() + timeout
    while clock() < deadline:
        line = source.next_line(min(POLL_SECONDS, deadline - clock()))
        if line is EOF:
            return EXIT_NO_MARKER
        if line is not TIMEOUT:
            if on_line is not None:
                on_line(line)
            if marker in line:
                return None
    return EXIT_TIMEOUT


def soak_lines(source, soak, clock, on_line=None):
    """Collect lines for soak seconds; return None when the stream ended early."""
    deadline = clock() + soak
    collected = []
    while clock() < deadline:
        line = source.next_line(min(POLL_SECONDS, deadline - clock()))
        if line is EOF:
            return None
        if line is not TIMEOUT:
            if on_line is not None:
                on_line(line)
            collected.append(line)
    return collected


def judge_soak(source, soak, clock, on_line=None):
    collected = soak_lines(source, soak, clock, on_line=on_line)
    if collected is None:
        return EXIT_NO_MARKER
    if count_heartbeats(collected) < int(SOAK_PASS_RATIO * soak):
        return EXIT_NO_MARKER
    return EXIT_OK


def hold_lines(source, seconds, clock, on_line=None):
    deadline = clock() + seconds
    while clock() < deadline:
        line = source.next_line(min(POLL_SECONDS, deadline - clock()))
        if line is EOF:
            return EXIT_NO_MARKER
        if line is not TIMEOUT:
            if on_line is not None:
                on_line(line)
            print(line, end="", flush=True)
    return EXIT_OK


def watch(source, timeout, marker, clock=time.monotonic, soak=0, hold_after_marker=0, on_line=None):
    """Return the exit code: marker (then optional soak), emulator exit, or timeout."""
    failure = wait_for_marker(source, timeout, marker, clock, on_line=on_line)
    if failure is not None:
        return failure
    if hold_after_marker:
        failure = hold_lines(source, hold_after_marker, clock, on_line=on_line)
        if failure != EXIT_OK:
            return failure
    if soak <= 0:
        return EXIT_OK
    return judge_soak(source, soak, clock, on_line=on_line)


def dump_sdmc_from_host(sdcard_dir, log=None):
    """Print ls -la and the launcher log segments (LAUNCHER_LOG_FILES) from host sdcard_dir (max 200 lines / 64 KiB each)."""
    sims2_dir = Path(sdcard_dir) / "switch" / "sims2"
    if not sims2_dir.is_dir():
        return
    out = ["=== SDMC ls BEGIN ==="]
    for entry in sorted(sims2_dir.iterdir())[:200]:
        out.append(entry.name)
    out.append("=== SDMC ls END ===")
    for fname in LAUNCHER_LOG_FILES:
        fpath = sims2_dir / fname
        if fpath.is_file():
            out.append(f"=== SDMC {fname} BEGIN ===")
            with fpath.open("rb") as handle:
                data = handle.read(65536).decode("utf-8", errors="replace").splitlines()[:200]
            out.extend(data)
            out.append(f"=== SDMC {fname} END ===")
    text = "\n".join(out) + "\n"
    sys.stdout.write(text)
    sys.stdout.flush()
    if log is not None:
        log.write(text)
        log.flush()


def clear_stale_sdcard_artifacts(sims2_dir: Path) -> None:
    """Remove logs and symlinks from previous runs so reused sdcard_dir is idempotent."""
    for name in LAUNCHER_LOG_FILES + ("sims2.log", "sims2-status.txt", "sims2.ini", "input.txt", "game.zip", "game"):
        target = sims2_dir / name
        if target.is_symlink() or target.is_file():
            target.unlink()


def run(context, image, nro, keys, timeout, marker=BOOT_MARKER, log_path=None, soak=0, sdmc=None, archive=None, sdcard_dir=None, fresh_sdcard=False, hold_after_marker=0, screenshot=None, screenshot_frame=0):
    if not Path(nro).is_file():
        raise ValueError("NRO must be an existing regular file: %s" % nro)
    if sdcard_dir is not None:
        sdcard_dir = Path(sdcard_dir)
        if not is_git_ignored(sdcard_dir, REPO_ROOT):
            raise ValueError("--sdcard-dir must be git-ignored: %s" % sdcard_dir)
        if fresh_sdcard and sdcard_dir.exists():
            import shutil
            shutil.rmtree(sdcard_dir, ignore_errors=True)
        sims2_dir = sdcard_dir / "switch" / "sims2"
        sims2_dir.mkdir(parents=True, exist_ok=True)
        clear_stale_sdcard_artifacts(sims2_dir)
        for p in (sdcard_dir, sdcard_dir / "switch", sims2_dir):
            p.chmod(0o777)
    require_docker(context)
    name = "sims2-switch-emulator-%s" % uuid.uuid4().hex[:12]
    cmd = docker_command(context, image, name, nro, keys, sdmc, archive)
    fbdir = "/sdcard-host/.fb" if (screenshot is not None and sdcard_dir is not None) else None
    if sdcard_dir is not None:
        idx = cmd.index("--rm") + 1
        cmd[idx:idx] = ["-v", f"{sdcard_dir.resolve()}:/sdcard-host:rw"]
        cmd[-1] = emulator_script(sdmc is not None, archive is not None, with_sdcard_dir=True, fbdir=fbdir)
    process = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    log = open(log_path, "w") if log_path else None
    source = ThreadLineSource(process.stdout, log)
    captured = [False]
    on_line = None
    if screenshot is not None and sdcard_dir is not None and screenshot_frame > 0:
        target = "SIMS2_SWITCH_FIRST_PRESENT frame=1" if screenshot_frame == 1 else f"SIMS2_SWITCH_PRESENT frame={screenshot_frame}"

        def on_line(line):
            if not captured[0] and target in line:
                if convert_screenshot(sdcard_dir / ".fb", Path(screenshot)):
                    captured[0] = True

    try:
        return watch(source, timeout, marker, soak=soak, hold_after_marker=hold_after_marker, on_line=on_line)
    finally:
        subprocess.run(["docker", "--context", context, "kill", name], capture_output=True)
        process.wait()
        source.close()
        if sdcard_dir is not None:
            dump_sdmc_from_host(sdcard_dir, log=log)
        if screenshot is not None and sdcard_dir is not None:
            save_screenshot(sdcard_dir / ".fb", Path(screenshot), capture=(screenshot_frame == 0 and not captured[0]))
        if log is not None:
            log.close()


def parse_arguments(argv):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--nro", type=Path, required=True)
    parser.add_argument("--keys", type=Path, required=True, help="directory with prod.keys")
    parser.add_argument("--timeout", type=int, required=True, help="seconds")
    parser.add_argument("--image", default=DEFAULT_IMAGE)
    parser.add_argument("--marker", default=BOOT_MARKER, help="text that signals success")
    parser.add_argument("--log", type=Path, help="tee emulator output to a file under /tmp")
    parser.add_argument("--soak", type=int, default=0,
                        help="seconds to keep reading after the marker; needs 90%% heartbeats")
    parser.add_argument("--hold-after-marker", type=int, default=0,
                        help="seconds to capture output after the marker without requiring heartbeats")
    parser.add_argument("--sdmc", type=Path, help="directory with EP9/TSBin game files, mounted read-only")
    parser.add_argument("--zip", type=Path, help="stored game ZIP mounted read-only (needs --sdmc with game.zmi)")
    parser.add_argument("--require-game-zip", action="store_true", help="require a readable game ZIP regardless of INI mode")
    parser.add_argument("--out", type=Path, help="output directory for run metadata JSON and filtered log")
    parser.add_argument("--input-script", type=Path, help="frame-indexed input.txt to copy into sdmc")
    parser.add_argument("--sdcard-dir", type=Path, default=REPO_ROOT / "build" / "emulator-sdcard",
                        help="git-ignored host directory mounted rw at /tmp/ryu/sdcard")
    parser.add_argument("--fresh-sdcard", action="store_true",
                        help="wipe --sdcard-dir before starting")
    parser.add_argument("--screenshot", type=Path,
                        help="save Xvfb framebuffer PNG under .playwright-mcp/")
    parser.add_argument("--screenshot-frame", type=int, default=0,
                        help="capture screenshot once when SIMS2_SWITCH_PRESENT frame=N is seen (0 = at exit)")
    return parser.parse_args(argv)


def validate_options(log, soak, hold_after_marker=0, screenshot_frame=0):
    """Raise ValueError for a log outside /tmp or a negative soak/hold/screenshot_frame."""
    if soak < 0:
        raise ValueError("soak must not be negative, got %d" % soak)
    if hold_after_marker < 0:
        raise ValueError("hold-after-marker must not be negative, got %d" % hold_after_marker)
    if screenshot_frame < 0:
        raise ValueError("screenshot-frame must not be negative, got %d" % screenshot_frame)
    if log is not None and not is_allowed_log_path(log):
        raise ValueError("log must be under %s: %s" % (LOG_ROOT, log))


def main(argv):
    arguments = parse_arguments(argv)
    try:
        validate_inputs(arguments.nro, arguments.keys, arguments.timeout)
        validate_options(arguments.log, arguments.soak, arguments.hold_after_marker, arguments.screenshot_frame)
        validate_game_zip(arguments.sdmc, arguments.zip, arguments.require_game_zip,
                          arguments.sdcard_dir, arguments.fresh_sdcard)
        if arguments.sdmc is not None:
            validate_sdmc(arguments.sdmc, REPO_ROOT)
            if is_inside(arguments.sdmc, arguments.keys) or is_inside(arguments.keys, arguments.sdmc):
                raise ValueError("SD and keys directories must be separate")
        if arguments.zip is not None:
            if arguments.sdmc is None:
                raise ValueError("--zip needs --sdmc")
            validate_zip(arguments.zip, arguments.sdmc)
        if arguments.screenshot is not None:
            validate_screenshot(arguments.screenshot, REPO_ROOT)
    except (ValueError, OSError) as error:
        print("invalid input: %s" % error, file=sys.stderr)
        return EXIT_INVALID_INPUT
    context = os.environ.get("SIMS2_DOCKER_CONTEXT", DEFAULT_CONTEXT)
    need_sdcard = arguments.sdmc is not None or arguments.screenshot is not None
    code = run(context, arguments.image, arguments.nro, arguments.keys, arguments.timeout,
               arguments.marker, arguments.log, arguments.soak, arguments.sdmc, arguments.zip,
               sdcard_dir=arguments.sdcard_dir if need_sdcard else None,
               fresh_sdcard=arguments.fresh_sdcard, hold_after_marker=arguments.hold_after_marker,
               screenshot=arguments.screenshot, screenshot_frame=arguments.screenshot_frame)
    print({EXIT_OK: "marker found", EXIT_TIMEOUT: "timeout",
           EXIT_NO_MARKER: "emulator exited without marker or soak failed"}[code])
    return code


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
