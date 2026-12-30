#!/usr/bin/env python3
"""Compile lifted generated/**/*.c with devkitA64 GCC inside the Docker toolchain image.

The repo and the main checkout's generated/ directory are mounted read-only; objects land in
build/switch/gen/obj and an object cache (keyed by source bytes, flags, compiler version) in
build/switch/gen/cache. Nothing produced here is ever committed.
"""
import argparse
import contextlib
import hashlib
import json
import os
import shutil
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from switch_toolchain import DEFAULT_CONTEXT, DEFAULT_IMAGE, require_docker

REPO_ROOT = Path(__file__).resolve().parent.parent
DEFAULT_OUT = REPO_ROOT / "build/switch/gen"
PATCHED_OUT = REPO_ROOT / "build/switch/gen-patched"
SWITCH_BUILD_ROOT = REPO_ROOT / "build/switch"
BUILDER_GLOBALS = ("ROOT", "GENERATED", "OUT", "RENDER_GEN")
EXERCISER_SOURCE = "switch/gen_probe/window_exerciser.c"
CONTAINER_SOURCE = "/src"
CONTAINER_GENERATED = "/src/generated"
CONTAINER_OUT = "/out"
COMPILER = "aarch64-none-elf-gcc"
COMPILER_PATH = "/opt/devkitpro/devkitA64/bin:/usr/local/bin:/usr/bin:/bin"
GIGABYTES_PER_JOB = 0.6
FLAGS = ("-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE "
         "-specs=/opt/devkitpro/libnx/switch.specs -D__SWITCH__ -fno-strict-aliasing -fwrapv "
         "-fvisibility=hidden -ffp-contract=off -fno-math-errno -g0 -ffunction-sections -w -O2 "
         "-DRECOMP_GENERATED_CODE -DRECOMP_LOCAL_REGS -DRECOMP_PLAIN_MEMORY -DVOID_GUEST_BASE_RUNTIME "
         # newlib does not declare bionic's _setjmp/_longjmp; its setjmp does not save the signal mask.
         "-D_setjmp=setjmp -D_longjmp=longjmp "
         "-I/src/android/runtime -I/opt/devkitpro/libnx/include")

# Runs inside the container: compile, then report wall time, peak RSS, .text size and nm -u.
CONTAINER_SCRIPT = r'''
import json, resource, subprocess, sys, time
compile_command, output = json.loads(sys.argv[1]), sys.argv[2]
start = time.monotonic()
done = subprocess.run(compile_command + ["-o", output], capture_output=True, text=True)
wall = time.monotonic() - start
rss_kilobytes = resource.getrusage(resource.RUSAGE_CHILDREN).ru_maxrss
report = {"returncode": done.returncode, "stderr": done.stderr[-4000:], "wall": wall,
          "rss_kilobytes": rss_kilobytes, "text_bytes": 0, "undefined": []}
if done.returncode == 0:
    sizes = subprocess.run(["aarch64-none-elf-size", "-A", output], capture_output=True, text=True).stdout
    for line in sizes.splitlines():
        fields = line.split()
        if fields and fields[0].startswith(".text"):
            report["text_bytes"] += int(fields[1])
    names = subprocess.run(["aarch64-none-elf-nm", "-u", output], capture_output=True, text=True).stdout
    report["undefined"] = [line.split()[-1] for line in names.splitlines() if line.split()]
print(json.dumps(report))
'''


def cache_key(source_bytes, flags, compiler_version):
    """SHA-256 hex over the source bytes, the flag string and the compiler version line."""
    digest = hashlib.sha256()
    for part in (source_bytes, flags.encode(), compiler_version.encode()):
        digest.update(len(part).to_bytes(8, "big"))
        digest.update(part)
    return digest.hexdigest()


def build_command(source_path, flags):
    """Return the compiler argv (without -o) for one source file."""
    return [COMPILER] + flags.split() + ["-c", str(source_path)]


def select_sample(paths, count, size_of=os.path.getsize):
    """Deterministic sample: smallest, median, largest, then evenly spaced by size."""
    if not paths:
        raise ValueError("cannot sample an empty list of files")
    ordered = sorted(paths, key=lambda path: (size_of(path), str(path)))
    if count >= len(ordered):
        return ordered
    chosen = list(dict.fromkeys(ordered[index] for index in (0, len(ordered) // 2, len(ordered) - 1)))
    rest = [path for path in ordered if path not in chosen]
    extra = max(count - len(chosen), 0)
    chosen += [rest[int((slot + 0.5) * len(rest) / extra)] for slot in range(extra)]
    return chosen[:count]


def default_generated_dir():
    """This checkout's own generated/ when it was lifted here (tools/lift_sims2.py), else the main checkout's
    (parent of git's common dir): a worktree that changes the lifter needs its own output."""
    own = REPO_ROOT / "generated"
    if (own / "dispatch/recomp_dispatch.c").is_file():
        return own
    common = subprocess.run(["git", "-C", str(REPO_ROOT), "rev-parse", "--git-common-dir"],
                            capture_output=True, text=True, check=True).stdout.strip()
    return (REPO_ROOT / common).resolve().parent / "generated"


def find_sources(generated_dir):
    """Return every .c below generated_dir, failing fast before any docker call."""
    if not generated_dir.is_dir():
        raise SystemExit("generated directory %s does not exist" % generated_dir)
    sources = sorted(generated_dir.rglob("*.c"))
    if not sources:
        raise SystemExit("generated directory %s has no .c files" % generated_dir)
    return sources


def job_count(requested):
    """Requested jobs, capped by available RAM at an estimated 0.6 GB RSS per job."""
    for line in Path("/proc/meminfo").read_text().splitlines():
        if line.startswith("MemAvailable:"):
            available_gigabytes = int(line.split()[1]) / (1024 * 1024)
            return max(1, min(requested, int(available_gigabytes / GIGABYTES_PER_JOB)))
    return max(1, requested)


def ensure_mountpoint():
    """Create the empty git-ignored generated/ dir docker needs as a mountpoint under the ro repo mount."""
    mountpoint = REPO_ROOT / "generated"
    if mountpoint.is_symlink():
        raise SystemExit("%s is a symlink; docker needs a real empty directory as mountpoint" % mountpoint)
    mountpoint.mkdir(exist_ok=True)


def docker_prefix(context, image, generated_dir, out_dir):
    compose = REPO_ROOT / "docker" / "switch" / "toolchain" / "compose.yml"
    return ["docker", "--context", context, "compose", "-f", str(compose),
            "run", "--rm", "--no-deps", "-e", "PATH=" + COMPILER_PATH,
            "-v", "%s:%s:ro" % (REPO_ROOT, CONTAINER_SOURCE),
            "-v", "%s:%s:ro" % (generated_dir, CONTAINER_GENERATED),
            "-v", "%s:%s" % (out_dir, CONTAINER_OUT), "toolchain"]


def compiler_version(prefix):
    done = subprocess.run(prefix + [COMPILER, "--version"], capture_output=True, text=True)
    if done.returncode != 0:
        raise SystemExit("cannot query compiler version: " + done.stderr.strip())
    return done.stdout.splitlines()[0]


@contextlib.contextmanager
def main_checkout_root(builder, main_root, out_dir):
    """Point the build_android globals at the main checkout (read) and out_dir (write); always restore."""
    saved = {name: getattr(builder, name) for name in BUILDER_GLOBALS}
    builder.ROOT, builder.GENERATED = main_root, main_root / "generated"
    builder.OUT, builder.RENDER_GEN = out_dir, out_dir / "gen"
    try:
        yield
    finally:
        for name, value in saved.items():
            setattr(builder, name, value)


def patched_sources(builder, main_root, out_dir):
    """[(origin, source_to_compile, extra_flags)] as the Android build patches them, plus the native enumeration."""
    with main_checkout_root(builder, main_root, out_dir):
        result = []
        for origin in builder.generated_sources():
            source, flags = builder.override_source(origin, local_xmm=True)
            result.append((origin, source, flags))
        result.append((builder.resource_enumeration_source(local_xmm=True),) * 2 + ([],))
    return result


def container_flag(flag):
    """Make a relative -I flag absolute inside the container (generated/ is a separate mount)."""
    if not flag.startswith("-I") or flag.startswith("-I/"):
        return flag
    return "-I" + CONTAINER_SOURCE + "/" + flag[2:]


def select_only(entries, substring):
    """Keep entries whose origin path contains substring; fail fast when none match."""
    chosen = [entry for entry in entries if substring in str(entry[0])]
    if not chosen:
        raise SystemExit("--only %r matches no patched generated source" % substring)
    return chosen


def container_path(source, generated_dir):
    if source.is_relative_to(generated_dir):
        return CONTAINER_GENERATED + "/" + source.relative_to(generated_dir).as_posix()
    return CONTAINER_SOURCE + "/" + source.relative_to(REPO_ROOT).as_posix()


class ObjectBuilder:
    """Compile one source through the cache or the container; returns a result dict."""

    def __init__(self, prefix, generated_dir, directories, version):
        self.prefix, self.generated_dir, self.version = prefix, generated_dir, version
        self.object_dir, self.cache_dir = directories

    def build(self, item):
        source, extra = item if isinstance(item, tuple) else (item, [])
        flags = " ".join([FLAGS] + [container_flag(flag) for flag in extra])
        key = cache_key(source.read_bytes(), flags, self.version)
        cached, target = self.cache_dir / (key + ".json"), self.object_dir / (source.stem + ".o")
        if cached.is_file():
            shutil.copy(self.cache_dir / (key + ".o"), target)
            return dict(json.loads(cached.read_text()), name=source.name, cache="hit")
        report = self.compile(source, target, flags)
        report.update(name=source.name, cache="miss")
        if report["returncode"] == 0:
            shutil.copy(target, self.cache_dir / (key + ".o"))
            cached.write_text(json.dumps(report))
        return report

    def compile(self, source, target, flags):
        command = build_command(container_path(source, self.generated_dir), flags)
        run = self.prefix + ["python3", "-c", CONTAINER_SCRIPT, json.dumps(command),
                             "%s/obj/%s" % (CONTAINER_OUT, target.name)]
        done = subprocess.run(run, capture_output=True, text=True)
        if done.returncode != 0:
            raise SystemExit("docker run failed for %s: %s" % (source, done.stderr.strip()))
        return json.loads(done.stdout.strip().splitlines()[-1])


def print_report(reports, wall_seconds):
    for report in reports:
        print("%-28s %-4s wall %6.1fs  rss %6.0f MB  .text %9d B" % (
            report["name"], report["cache"], report["wall"], report["rss_kilobytes"] / 1024,
            report["text_bytes"]))
    hits = sum(1 for report in reports if report["cache"] == "hit")
    print("total: %d files, %d cache hit, %d miss, .text %d B, elapsed %.1fs" % (
        len(reports), hits, len(reports) - hits, sum(r["text_bytes"] for r in reports), wall_seconds))


def write_undefined_report(reports, path):
    path.parent.mkdir(parents=True, exist_ok=True)
    lines = ["# %s\n%s\n" % (report["name"], "\n".join(report["undefined"])) for report in reports]
    path.write_text("\n".join(lines))


def failed(reports):
    return [report for report in reports if report["returncode"] != 0]


def parse_arguments(argv):
    parser = argparse.ArgumentParser(description=__doc__)
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--sample", type=int, default=4, metavar="N")
    group.add_argument("--all", action="store_true")
    parser.add_argument("--generated-dir", type=Path)
    parser.add_argument("--jobs", type=int, default=os.cpu_count() or 1)
    parser.add_argument("--cache-dir", type=Path)
    parser.add_argument("--out", type=Path)
    parser.add_argument("--variant", choices=("raw", "patched"), default="raw")
    parser.add_argument("--only", metavar="ORIGIN_SUBSTRING")
    parser.add_argument("--image", default=DEFAULT_IMAGE)
    parser.add_argument("--with-exerciser", action="store_true")
    parser.add_argument("--undefined-report", type=Path)
    return parser.parse_args(argv)


def choose_sources(arguments, generated_dir):
    """Work list of (source, extra_flags) for the chosen variant."""
    if arguments.variant == "patched":
        import build_android
        entries = patched_sources(build_android, generated_dir.parent, SWITCH_BUILD_ROOT)
        entries = select_only(entries, arguments.only) if arguments.only else entries
        return [(source, flags) for _, source, flags in entries]
    if arguments.only:
        raise SystemExit("--only needs --variant patched")
    sources = find_sources(generated_dir)
    sources = sources if arguments.all else select_sample(sources, arguments.sample)
    return [(source, []) for source in sources]


def main(argv):
    arguments = parse_arguments(argv)
    generated_dir = (arguments.generated_dir or default_generated_dir()).resolve()
    find_sources(generated_dir)
    sources = choose_sources(arguments, generated_dir)
    if arguments.with_exerciser:
        sources = [(REPO_ROOT / EXERCISER_SOURCE, [])] + sources
    context = os.environ.get("SIMS2_DOCKER_CONTEXT", DEFAULT_CONTEXT)
    require_docker(context)
    ensure_mountpoint()
    default_out = PATCHED_OUT if arguments.variant == "patched" else DEFAULT_OUT
    out_dir = (arguments.out or default_out).resolve()
    object_dir, cache_dir = out_dir / "obj", (arguments.cache_dir or out_dir / "cache").resolve()
    for directory in (object_dir, cache_dir):
        directory.mkdir(parents=True, exist_ok=True)
    prefix = docker_prefix(context, arguments.image, generated_dir, out_dir)
    builder = ObjectBuilder(prefix, generated_dir, (object_dir, cache_dir), compiler_version(prefix))
    start = time.monotonic()
    with ThreadPoolExecutor(job_count(arguments.jobs)) as pool:
        reports = list(pool.map(builder.build, sources))
    print_report(reports, time.monotonic() - start)
    if arguments.undefined_report:
        write_undefined_report(reports, arguments.undefined_report)
    for report in failed(reports):
        print("COMPILE ERROR in %s:\n%s" % (report["name"], report["stderr"]), file=sys.stderr)
    return 1 if failed(reports) else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
