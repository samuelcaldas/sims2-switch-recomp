"""Boot a Switch NRO in the Ryujinx container and wait for the boot marker.

Exit codes: 0 marker seen, 2 invalid input, 3 timeout, 4 emulator ended without marker.
The keys directory is mounted read-only; key contents are never read or printed here.
"""
import argparse
import os
import queue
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
EMULATOR_SCRIPT = (
    "set -eu; mkdir -p /tmp/ryu/system; "
    "ln -s /keys/prod.keys /tmp/ryu/system/prod.keys; "
    "cp /work/app.nro /tmp/app.nro; "  # Ryujinx opens the NRO read-write
    "Xvfb :99 -screen 0 1280x720x24 >/dev/null 2>&1 & sleep 1; "
    "DISPLAY=:99 exec Ryujinx --root-data-dir /tmp/ryu "
    "--memory-manager-mode SoftwarePageTable --graphics-backend OpenGl /tmp/app.nro"
)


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


def docker_command(context, image, name, nro, keys):
    return ["docker", "--context", context, "run", "--rm", "--name", name,
            "--network", "none", "--security-opt", "no-new-privileges",
            "-v", "%s:/work/app.nro:ro" % nro.resolve(),
            "-v", "%s:/keys:ro" % keys.resolve(),
            image, "sh", "-c", EMULATOR_SCRIPT]


def pump_lines(stream, lines):
    for line in stream:
        lines.put(line)
    lines.put(None)


def watch(process, timeout):
    """Return the exit code from streaming emulator output until marker, exit or timeout."""
    lines = queue.Queue()
    threading.Thread(target=pump_lines, args=(process.stdout, lines), daemon=True).start()
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        try:
            line = lines.get(timeout=POLL_SECONDS)
        except queue.Empty:
            continue
        if line is None:
            return EXIT_NO_MARKER
        if BOOT_MARKER in line:
            return EXIT_OK
    return EXIT_TIMEOUT


def run(context, image, nro, keys, timeout):
    require_docker(context)
    name = "sims2-switch-emulator-%s" % uuid.uuid4().hex[:12]
    process = subprocess.Popen(docker_command(context, image, name, nro, keys),
                               stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    try:
        return watch(process, timeout)
    finally:
        subprocess.run(["docker", "--context", context, "kill", name], capture_output=True)
        process.wait()


def main(argv):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--nro", type=Path, required=True)
    parser.add_argument("--keys", type=Path, required=True, help="directory with prod.keys")
    parser.add_argument("--timeout", type=int, required=True, help="seconds")
    parser.add_argument("--image", default=DEFAULT_IMAGE)
    arguments = parser.parse_args(argv)
    try:
        validate_inputs(arguments.nro, arguments.keys, arguments.timeout)
    except ValueError as error:
        print("invalid input: %s" % error, file=sys.stderr)
        return EXIT_INVALID_INPUT
    context = os.environ.get("SIMS2_DOCKER_CONTEXT", DEFAULT_CONTEXT)
    code = run(context, arguments.image, arguments.nro, arguments.keys, arguments.timeout)
    print({EXIT_OK: "marker found", EXIT_TIMEOUT: "timeout",
           EXIT_NO_MARKER: "emulator exited without marker"}[code])
    return code


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
