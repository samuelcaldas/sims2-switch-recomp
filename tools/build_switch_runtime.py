#!/usr/bin/env python3
"""Compile the Win32 compat host runtime (android/host, android/render, MojoShader) for Horizon.

Sources are compiled one by one with devkitA64 GCC inside the Docker toolchain image; the repo is
mounted read-only at /src, objects and the object cache live under build/switch/runtime. The
report maps each repo-relative source to "pass" or "fail: <first error line>". Nothing produced
here is ever committed.
"""
import argparse
import hashlib
import json
import os
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import build_android as B
from switch_toolchain import DEFAULT_CONTEXT, DEFAULT_IMAGE, require_docker

REPO_ROOT = Path(__file__).resolve().parent.parent
OUT_DIR = REPO_ROOT / "build/switch/runtime"
GEN_DIR = REPO_ROOT / "build/switch/gen"
GEN_PATCHED = REPO_ROOT / "build/switch/gen-patched/obj"
LINK_DIR = REPO_ROOT / "build/switch/m3"
LINK_TARGET = "sims2_m3"
COMPILER = "aarch64-none-elf-gcc"
COMPILER_PATH = "/opt/devkitpro/devkitA64/bin:/usr/local/bin:/usr/bin:/bin"
EXCLUDED_HOST = frozenset({"android_main.c", "perf_hint.c", "guest_mem_posix.c", "audio.c"})
EXCLUDED_RENDER = frozenset({"s2r_vulkan.c", "s2r_vkdriver.c"})
GIGABYTES_PER_JOB = 0.6
MACHINE_FLAGS = ["-march=armv8-a+crc+crypto", "-mtune=cortex-a57", "-mtp=soft", "-fPIE", "-D__SWITCH__"]
HOST_FLAGS = MACHINE_FLAGS + [
    "-DVOID_GUEST_BASE_RUNTIME", "-DVOID_SWITCH_M3_GAME_INPUT", "-O2", "-std=gnu11", "-Wall", "-Wno-unused-function",
    "-Wno-unused-variable", "-DRECOMP_TRACE", "-D_setjmp=setjmp", "-D_longjmp=longjmp",
    "-fno-strict-aliasing", "-fwrapv", "-fvisibility=hidden", "-ffp-contract=off", "-fno-math-errno",
    "-ffunction-sections", "-Iswitch/compat/include", "-Iandroid/runtime", "-Iandroid/host", "-Iswitch/runtime",
    "-Iswitch/host", "-Iswitch/app", "-Iswitch/launcher", "-Iswitch/platform",
    "-I/opt/devkitpro/libnx/include", "-isystem", "/opt/devkitpro/portlibs/switch/include"]
RENDER_FLAGS = ["-Iandroid/render", "-Iswitch/render", "-Ireference/mojoshader", "-Ibuild/switch/gen"]
MOJO_EXTRA_FLAGS = ["-O2", "-w", "-Ireference/mojoshader", "-Iandroid/runtime"]
MOJO_PATCHED_FILE = "profiles/mojoshader_profile_glsl.c"

# Runs inside the container: compile one file, print a JSON result with the first error line.
CONTAINER_SCRIPT = r'''
import json, subprocess, sys
command, output = json.loads(sys.argv[1]), sys.argv[2]
done = subprocess.run(command + ["-o", output], capture_output=True, text=True)
print(json.dumps({"returncode": done.returncode, "stderr": done.stderr[-4000:]}))
'''


def relative(path):
    return Path(path).resolve().relative_to(REPO_ROOT).as_posix()


def glob_c(directory, excluded):
    return [path for path in sorted(directory.glob("*.c")) if path.name not in excluded]


def runtime_sources():
    """Absolute paths of every runtime source compiled for the Switch (see the M3 plan, Task 6)."""
    host = [path for path in B.host_sources() if path.name not in EXCLUDED_HOST]
    mojo = [REPO_ROOT / B.MOJO_DIR / name for name in B.MOJO_SOURCES]
    switch = [path for folder in ("compat", "runtime") for path in glob_c(REPO_ROOT / "switch" / folder, ())]
    return host + glob_c(REPO_ROOT / "android/render", EXCLUDED_RENDER) + mojo + switch


def host_flags():
    """Flags for host and render sources, repo-root relative (the container's working dir is /src)."""
    return list(HOST_FLAGS)


def mojo_flags():
    """Machine flags, the -D flags of the Android MojoShader build, and the include path."""
    return MACHINE_FLAGS + [flag for flag in B.MOJO_FLAGS if flag.startswith("-D")] + MOJO_EXTRA_FLAGS


def flags_for(source):
    relative_path = relative(source)
    if relative_path.startswith(B.MOJO_DIR + "/"):
        return mojo_flags()
    return host_flags() + (RENDER_FLAGS if relative_path.startswith("android/render/") else [])


# Every repo folder on the include path of the flags above (tools/check_switch_sweep_header_digest.py checks it).
HEADER_FOLDERS = ("android", "switch/compat", "switch/host", "switch/app", "switch/launcher", "switch/platform",
                  "switch/render", "switch/runtime", "reference/mojoshader")


# Suffixes of the files a runtime source includes inside those folders, and the included sources outside them (the
# patched dlmalloc is #included by memory.c); the check scans every quoted #include of the runtime sources for the rest.
DIGEST_SUFFIXES = (".h", ".inc")
# stories_kernels.c (upstream 0.6-dev) includes these sources again with other addresses.
DIGEST_EXTRA_FILES = ("reference/dlmalloc/doc/dlalloc-2.8.6/malloc.c",) + tuple("android/host/%s.c" % name for name in (
    "crt_native", "sims2_bc1", "sims2_fast", "sims2_load", "sims2_normalmap", "sims2_pixels", "sims2_rgb24", "sims2_shaderasm"))


def digest_paths():
    """Every file besides a source's own bytes that the digest hashes: headers, .inc fragments, included sources."""
    folders = [REPO_ROOT / name for name in HEADER_FOLDERS]
    found = {path for folder in folders if folder.is_dir() for suffix in DIGEST_SUFFIXES
             for path in folder.rglob("*" + suffix)}
    found.update(path for path in (REPO_ROOT / name for name in DIGEST_EXTRA_FILES) if path.is_file())
    return sorted(found) + [GEN_DIR / "s2r_builtins.inc"]


def header_digest():
    """SHA-256 over every header, .inc fragment, included source and the generated shader include a source may read."""
    digest = hashlib.sha256()
    for path in digest_paths():
        digest.update(path.name.encode() + path.read_bytes())
    return digest.hexdigest()


def cache_key(source_bytes, flags, compiler_version, headers):
    digest = hashlib.sha256()
    for part in (source_bytes, " ".join(flags).encode(), compiler_version.encode(), headers.encode()):
        digest.update(len(part).to_bytes(8, "big"))
        digest.update(part)
    return digest.hexdigest()


def first_error_line(stderr):
    lines = [line.strip() for line in stderr.splitlines() if line.strip()]
    errors = [line for line in lines if "error" in line]
    return (errors or lines or ["compiler failed without output"])[0]


def result_text(report):
    return "pass" if report["returncode"] == 0 else "fail: " + first_error_line(report["stderr"])


def object_digest(path):
    """SHA-256 of an object file, or None when it does not exist."""
    return hashlib.sha256(path.read_bytes()).hexdigest() if path.is_file() else None


def with_object_digest(report, path):
    """The report plus the digest of the object the compile produced (None for a failed compile)."""
    return dict(report, object_sha256=object_digest(path))


def object_matches(report, path):
    """True while obj/ still holds the object this cached report describes (the cache stores no objects)."""
    digest = report.get("object_sha256")
    return digest is not None and digest == object_digest(path)


def object_path(source):
    return OUT_DIR / "obj" / ("%s.o" % relative(source).replace("/", "__"))


def stale_objects(obj_dir, sources):
    """Objects in obj_dir that no current source produces."""
    wanted = {object_path(source).name for source in sources}
    return sorted(path for path in Path(obj_dir).glob("*.o") if path.name not in wanted)


def ensure_mojoshader_patched():
    """Apply the repo's reviewed MojoShader patch when the profile file is not the pinned one."""
    import prepare_dependencies
    manifest = json.loads((REPO_ROOT / "dependencies.json").read_text(encoding="utf-8"))
    expected = manifest["mojoshader"]["patched_files"][MOJO_PATCHED_FILE]
    data = (REPO_ROOT / B.MOJO_DIR / MOJO_PATCHED_FILE).read_bytes().replace(b"\r\n", b"\n")
    if hashlib.sha256(data).hexdigest() == expected:
        return False
    prepare_dependencies.prepare("mojoshader", "dlmalloc")
    return True


def docker_prefix(context, image):
    compose = REPO_ROOT / "docker" / "switch" / "toolchain" / "compose.yml"
    return ["docker", "--context", context, "compose", "-f", str(compose),
            "run", "--rm", "--no-deps", "-w", "/src",
            "-e", "PATH=" + COMPILER_PATH, "-v", "%s:/src:ro" % REPO_ROOT,
            "-v", "%s:/out" % OUT_DIR, "toolchain"]


def compiler_version(prefix):
    done = subprocess.run(prefix + [COMPILER, "--version"], capture_output=True, text=True)
    if done.returncode != 0:
        raise SystemExit("cannot query compiler version: " + done.stderr.strip())
    return done.stdout.splitlines()[0]


class ObjectBuilder:
    """Compile one source through the cache or the container; returns (repo-relative path, report)."""

    def __init__(self, prefix, version, headers):
        self.prefix, self.version, self.headers = prefix, version, headers

    def build(self, source):
        flags = flags_for(source)
        key = cache_key(source.read_bytes(), flags, self.version, self.headers)
        cached = OUT_DIR / "cache" / (key + ".json")
        if cached.is_file():
            report = json.loads(cached.read_text())
            if report["returncode"] != 0 or object_matches(report, object_path(source)):
                return relative(source), report
        report = with_object_digest(self.compile(source, flags, key), object_path(source))
        cached.write_text(json.dumps(report))
        return relative(source), report

    def compile(self, source, flags, key):
        command = [COMPILER] + flags + ["-c", "/src/" + relative(source)]
        run = self.prefix + ["python3", "-c", CONTAINER_SCRIPT, json.dumps(command),
                             "/out/obj/%s.o" % relative(source).replace("/", "__")]
        done = subprocess.run(run, capture_output=True, text=True)
        if done.returncode != 0:
            raise SystemExit("docker run failed for %s: %s" % (source, done.stderr.strip()))
        return json.loads(done.stdout.strip().splitlines()[-1])


def job_count(requested):
    """Requested jobs, capped by available RAM at an estimated 0.6 GB RSS per job."""
    for line in Path("/proc/meminfo").read_text().splitlines():
        if line.startswith("MemAvailable:"):
            return max(1, min(requested, int(int(line.split()[1]) / (1024 * 1024) / GIGABYTES_PER_JOB)))
    return max(1, requested)


def sweep(jobs, context, image):
    """Compile every runtime source; return {repo-relative path: result text} and the reports."""
    require_docker(context)
    B.render_builtins()
    for name in ("obj", "cache"):
        (OUT_DIR / name).mkdir(parents=True, exist_ok=True)
    prefix = docker_prefix(context, image)
    builder = ObjectBuilder(prefix, compiler_version(prefix), header_digest())
    for stale in stale_objects(OUT_DIR / "obj", runtime_sources()):
        stale.unlink()
    with ThreadPoolExecutor(job_count(jobs)) as pool:
        reports = dict(pool.map(builder.build, runtime_sources()))
    return {path: result_text(report) for path, report in reports.items()}


def missing_link_objects():
    """Empty string when every runtime and generated object exists, else the reason the link cannot start."""
    from build_switch_generated import default_generated_dir, find_sources
    runtime = ["%s.o" % relative(path).replace("/", "__") for path in runtime_sources()]
    generated = [path.stem + ".o" for path in find_sources(default_generated_dir())] + ["sims2_resource_enum.o"]
    lacking = [name for name in runtime if not (OUT_DIR / "obj" / name).is_file()]
    lacking += [name for name in generated if not (GEN_PATCHED / name).is_file()]
    return "missing %d objects (first: %s); run the sweep and tools/build_switch_generated.py --variant patched" % (
        len(lacking), lacking[0]) if lacking else ""


def link_prefix(context):
    """docker compose run argv for the link: repo ro at /src, objects ro, output at /out."""
    compose = REPO_ROOT / "docker" / "switch" / "toolchain" / "compose.yml"
    return ["docker", "--context", context, "compose", "-f", str(compose),
            "run", "--rm", "--no-deps", "-e", "PATH=" + COMPILER_PATH,
            "-v", "%s:/src:ro" % REPO_ROOT, "-v", "%s:/runtime_obj:ro" % (OUT_DIR / "obj"),
            "-v", "%s:/gen_obj:ro" % GEN_PATCHED, "-v", "%s:/out" % LINK_DIR]


def run_link(prefix, image):
    """Run make M3_LINK=1 and return the combined output (never raises on a failed link)."""
    LINK_DIR.mkdir(parents=True, exist_ok=True)
    sha = subprocess.check_output(["git", "-C", str(REPO_ROOT), "rev-parse", "--short", "HEAD"], text=True).strip()
    dirty = 1 if subprocess.check_output(["git", "-C", str(REPO_ROOT), "status", "--porcelain"], text=True).strip() else 0
    from datetime import datetime, timezone
    epoch = os.environ.get("SOURCE_DATE_EPOCH")
    if epoch:
        built_utc = datetime.fromtimestamp(int(epoch), tz=timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")
    else:
        built_utc = subprocess.check_output(
            ["git", "-C", str(REPO_ROOT), "show", "-s", "--format=%cI", "HEAD"], text=True
        ).strip()
    build_defs = (
        f'-DSIMS2_BUILD_SHA=\\"{sha}\\" '
        f'-DSIMS2_BUILD_DIRTY={dirty} '
        f'-DSIMS2_BUILD_UTC=\\"{built_utc}\\"'
    )
    command = prefix + ["-w", "/src/switch", "toolchain", "make", "OUTPUT_DIR=/out", "SOURCE_DIR=m3/src",
                        "TARGET=" + LINK_TARGET, "M3_LINK=1", "RUNTIME_OBJECT_DIR=/runtime_obj",
                        f"BUILD_ID_CFLAGS={build_defs}",
                        "GEN_OBJECT_DIR=/gen_obj"]
    env = dict(os.environ, SIMS2_UID=str(os.getuid()), SIMS2_GID=str(os.getgid()))
    done = subprocess.run(command, capture_output=True, text=True, env=env)
    return "exit %d\n%s%s" % (done.returncode, done.stdout, done.stderr)


def read_link_map():
    path = LINK_DIR / (LINK_TARGET + ".map")
    return path.read_text(errors="replace") if path.is_file() else ""


def refresh_stale_objects(jobs_context, image):
    """Call sweep() so ObjectBuilder's hash cache recompiles any runtime source whose content or flags changed."""
    sweep(os.cpu_count() or 1, jobs_context, image)


def link(jobs_context, image):
    """Link build/switch/m3/sims2_m3.nro: refresh stale runtime objects first, then abort before docker when any is missing."""
    refresh_stale_objects(jobs_context, image)
    reason = missing_link_objects()
    if reason:
        raise SystemExit(reason)
    require_docker(jobs_context)
    nro = LINK_DIR / (LINK_TARGET + ".nro")
    nro.unlink(missing_ok=True)  # an NRO from an earlier build must never pass for this link
    output = run_link(link_prefix(jobs_context), image)
    print(output[-6000:])
    if not output.startswith("exit 0\n"):
        nro.unlink(missing_ok=True)
        raise SystemExit("link failed: %s" % output.splitlines()[0])
    if not nro.is_file():
        raise SystemExit("link failed: no %s.nro produced" % LINK_TARGET)


def parse_arguments(argv):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--compile-only", action="store_true", help="compile and report (the only mode so far)")
    parser.add_argument("--link", action="store_true", help="link build/switch/m3/sims2_m3.nro from existing objects")
    parser.add_argument("--report", type=Path)
    parser.add_argument("--require-clean", action="store_true")
    parser.add_argument("--jobs", type=int, default=os.cpu_count() or 1)
    parser.add_argument("--image", default=DEFAULT_IMAGE)
    return parser.parse_args(argv)


def main(argv):
    arguments = parse_arguments(argv)
    if arguments.link:
        link(os.environ.get("SIMS2_DOCKER_CONTEXT", DEFAULT_CONTEXT), arguments.image)
        return 0
    B.OUT, B.RENDER_GEN = REPO_ROOT / "build/switch", GEN_DIR
    patched = ensure_mojoshader_patched()
    context = os.environ.get("SIMS2_DOCKER_CONTEXT", DEFAULT_CONTEXT)
    results = sweep(arguments.jobs, context, arguments.image)
    failures = sorted(path for path, text in results.items() if text != "pass")
    if arguments.report:
        arguments.report.parent.mkdir(parents=True, exist_ok=True)
        arguments.report.write_text(json.dumps(results, indent=1, sort_keys=True) + "\n")
    print("mojoshader patch applied: %s; files %d, pass %d, fail %d"
          % (patched, len(results), len(results) - len(failures), len(failures)))
    return 1 if arguments.require_clean and failures else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
