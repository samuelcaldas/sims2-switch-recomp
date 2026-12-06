"""E1/E10 host check: the block cache writes back when fcntl(F_DUPFD) is unsupported (libnx), and when reopening the path is refused."""
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def main() -> int:
    with tempfile.TemporaryDirectory() as tmp:
        binary = Path(tmp) / "test_readcache_no_fd_dup"
        compile_command = ["cc", "-std=gnu11", "-O0", "-g", "-ffunction-sections", "-Wl,--gc-sections", "-DVOID_DESKTOP_TEST", "-D_GNU_SOURCE", "-fno-strict-aliasing", "-w", "-I", str(ROOT / "android" / "host"), "-I", str(ROOT / "android" / "runtime"),
                           "-o", str(binary), str(ROOT / "tools" / "test_readcache_no_fd_dup.c"), "-lpthread"]
        built = subprocess.run(compile_command, capture_output=True, text=True)
        if built.returncode:
            print(built.stderr, file=sys.stderr)
            print("FAIL: test_readcache_no_fd_dup.c does not compile")
            return 1
        ran = subprocess.run([str(binary), str(Path(tmp) / "AudioErrors.log"), str(Path(tmp) / "Refused.log")], capture_output=True, text=True)
        print(ran.stdout.strip() or ran.stderr.strip()[-400:])
        if ran.returncode:
            print("FAIL: write-back without F_DUPFD")
            return 1
    print("OK: readcache no-fd-dup check")
    return 0


if __name__ == "__main__":
    sys.exit(main())
