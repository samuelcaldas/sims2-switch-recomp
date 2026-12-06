"""Job-kind registry: allowlisted kinds, resource classes, schemas and fixed argv builders."""
import sys
import hashlib
from dataclasses import dataclass, field
from pathlib import Path

import tq_kind_args as args
from tq_errors import InvalidInput, NotRunnable
from switch_emulator_zip import effective_ini, validate_game_zip, INI_LIMIT, ZipMissingError

BOOT_MARKER = "SIMS2_SWITCH_BOOT_OK"
RUNNER_GRACE_SECONDS = 120
TEMP_LOG = "/tmp/tq-%s.emulator.log"


@dataclass(frozen=True)
class Kind:
    name: str
    resource: str
    default_timeout: int
    schema: dict
    needs_docker: bool
    build: object


@dataclass
class Invocation:
    argv: list
    extra: dict = field(default_factory=dict)


def script_path(worktree, name):
    path = Path(worktree) / "tools" / name
    if not path.is_file():
        raise NotRunnable("script-missing", "tools/%s does not exist in this worktree" % name)
    return path


def supports(script, flag):
    return flag in script.read_text(errors="replace")


def build_check(arguments, worktree, config, job_id):
    return Invocation([sys.executable, str(script_path(worktree, arguments["script"]))])


def build_check_all(arguments, worktree, config, job_id):
    argv = [sys.executable, str(script_path(worktree, "check_switch_all.py"))]
    if arguments["require_all"]:
        argv.append("--require-all")
    if arguments.get("group") in ("fast", "slow"):
        argv.append("--" + arguments["group"])
    return Invocation(argv)


def build_docs(arguments, worktree, config, job_id):
    return Invocation([sys.executable, str(script_path(worktree, "check_switch_docs.py"))])


def build_nro(arguments, worktree, config, job_id):
    script = script_path(worktree, "build_switch.py")
    output = Path(worktree) / arguments["output"]
    argv = [sys.executable, str(script), "--output", str(output), "--source", arguments["source"],
            "--target", arguments["target"]]
    nro = "%s/%s.nro" % (arguments["output"], arguments["target"])
    return Invocation(argv, {"nro": str(Path(worktree) / nro), "nro_display": nro})


def build_generated(arguments, worktree, config, job_id):
    script = script_path(worktree, "build_switch_generated.py")
    argv = [sys.executable, str(script)]
    argv += {"sample": [], "all": ["--all"], "patched": ["--all", "--variant", "patched"]}[arguments["mode"]]
    if arguments["mode"] == "patched" and not supports(script, "--variant"):
        raise NotRunnable("unsupported-mode", "this worktree's build_switch_generated.py has no --variant")
    if arguments["jobs"]:
        argv += ["--jobs", str(arguments["jobs"])]
    report = "/tmp/tq-%s.undefined.txt" % job_id
    return Invocation(argv + ["--undefined-report", report], {"undefined_report": report})


def build_runtime(arguments, worktree, config, job_id):
    script = script_path(worktree, "build_switch_runtime.py")
    if arguments["target"] == "compile":
        return Invocation([sys.executable, str(script), "--compile-only", "--require-clean"])
    nro = "build/switch/m3/sims2_m3.nro"
    extra = {"nro": str(Path(worktree) / nro), "nro_display": nro}
    return Invocation([sys.executable, str(script), "--link"], extra)


def emulator_options(arguments, config, runner):
    options = []
    for flag, section in (("--sdmc", "sdmc"), ("--zip", "zip")):
        if not arguments[section]:
            continue
        if not supports(runner, flag):
            raise NotRunnable("runner-lacks-" + section, "run_switch_emulator.py has no %s option" % flag)
        options += [flag, str(config.path(section, arguments[section]))]
    return options


def build_emulator(arguments, worktree, config, job_id):
    runner = script_path(worktree, "run_switch_emulator.py")
    nro = Path(worktree) / arguments["nro"]
    if not nro.is_file():
        raise NotRunnable("nro-missing", "NRO not found: %s" % arguments["nro"])
    if not config.has("keys", arguments["keys"]):
        raise NotRunnable("keys-not-configured", "set keys.default in build/queue/config.json or TQ_KEYS_DIR")
    sdmc = config.path("sdmc", arguments["sdmc"]) if arguments["sdmc"] else None
    archive = config.path("zip", arguments["zip"]) if arguments["zip"] else None
    try:
        validate_game_zip(sdmc, archive, arguments["require_zip"], Path(worktree) / "build/emulator-sdcard")
    except ZipMissingError as error:
        raise NotRunnable("zip-missing", str(error)) from error
    except ValueError as error:
        raise NotRunnable("ini-invalid", str(error)) from error
    except OSError as error:
        raise NotRunnable("ini-unreadable", "não foi possível ler sims2.ini") from error
    log = TEMP_LOG % job_id
    argv = [sys.executable, str(runner), "--nro", str(nro), "--keys", str(config.path("keys", arguments["keys"])),
            "--timeout", str(arguments["timeout"]), "--marker", arguments["marker"], "--log", log]
    if arguments["soak"]:
        argv += ["--soak", str(arguments["soak"])]
    if arguments["hold_after_marker"]:
        argv += ["--hold-after-marker", str(arguments["hold_after_marker"])]
    if arguments["require_zip"]:
        if not supports(runner, "--require-game-zip"):
            raise NotRunnable("runner-lacks-require-zip", "runner does not support --require-game-zip")
        argv += ["--require-game-zip"]
    extra = {"emulator_log": log}
    if arguments["screenshot"]:
        if not supports(runner, "--screenshot"):
            raise NotRunnable("runner-lacks-screenshot", "runner does not support --screenshot")
        shot = Path(worktree) / ".playwright-mcp" / ("emu-%s.png" % job_id)
        argv += ["--screenshot", str(shot)]
        extra["screenshot"] = str(shot)
    if arguments["screenshot_frame"] > 0:
        if not supports(runner, "--screenshot-frame"):
            raise NotRunnable("runner-lacks-screenshot-frame", "runner does not support --screenshot-frame")
        argv += ["--screenshot-frame", str(arguments["screenshot_frame"])]
    argv += emulator_options(arguments, config, runner)
    return Invocation(argv, extra)


def schema(default_timeout, **specific):
    return {"timeout": args.ArgSpec(args.integer(1, 86400), default_timeout), **specific}


LIGHT, HEAVY, EMULATOR = "light", "heavy", "emulator"
BUILD_TIMEOUT, CHECK_TIMEOUT, EMULATOR_TIMEOUT = 3600, 1800, 900
REGISTRY = {kind.name: kind for kind in (
    Kind("check", LIGHT, CHECK_TIMEOUT, schema(CHECK_TIMEOUT, script=args.ArgSpec(args.check_script)),
         False, build_check),
    Kind("check_all", LIGHT, CHECK_TIMEOUT,
         schema(CHECK_TIMEOUT, require_all=args.ArgSpec(args.boolean, False),
                group=args.ArgSpec(args.choice("all", "fast", "slow"), "all")), False, build_check_all),
    Kind("build_nro", HEAVY, BUILD_TIMEOUT, schema(
        BUILD_TIMEOUT, source=args.ArgSpec(args.relative_under("switch", joined=True), "src"),
        target=args.ArgSpec(args.name, "sims2"),
        output=args.ArgSpec(args.relative_under("build"), "build/switch")), True, build_nro),
    Kind("build_generated", HEAVY, BUILD_TIMEOUT, schema(
        BUILD_TIMEOUT, mode=args.ArgSpec(args.choice("sample", "all", "patched"), "sample"),
        jobs=args.ArgSpec(args.integer(0, 64), 0)), True, build_generated),
    Kind("build_runtime", HEAVY, BUILD_TIMEOUT,
         schema(BUILD_TIMEOUT, target=args.ArgSpec(args.choice("compile", "link"), "compile")),
         True, build_runtime),
    Kind("emulator", EMULATOR, EMULATOR_TIMEOUT, schema(
        EMULATOR_TIMEOUT, nro=args.ArgSpec(args.relative_under("build")),
        marker=args.ArgSpec(args.name, BOOT_MARKER), soak=args.ArgSpec(args.integer(0, 3600), 0),
        hold_after_marker=args.ArgSpec(args.integer(0, 3600), 0),
        require_zip=args.ArgSpec(args.boolean, False),
        keys=args.ArgSpec(args.alias("keys"), "default"), sdmc=args.optional(args.alias("sdmc")),
        zip=args.optional(args.alias("zip")), log=args.ArgSpec(args.boolean, True),
        screenshot=args.ArgSpec(args.boolean, False),
        screenshot_frame=args.ArgSpec(args.integer(0, 1000000), 0),
        cache=args.ArgSpec(args.boolean, False)), True, build_emulator),
    Kind("docs_check", LIGHT, CHECK_TIMEOUT, schema(CHECK_TIMEOUT), False, build_docs),
)}


def normalize_args(kind_name, raw, worktree, config):
    """Validate `raw` (strings) for `kind_name`; return normalised arguments with defaults."""
    if kind_name not in REGISTRY:
        raise InvalidInput("unknown kind %r; allowed: %s" % (kind_name, ", ".join(sorted(REGISTRY))))
    return args.normalize(REGISTRY[kind_name].schema, raw, args.ArgContext(Path(worktree), config))


def build_invocation(kind_name, arguments, worktree, config, job_id):
    """The fixed argv (a list, never a shell line) for the job, or NotRunnable."""
    return REGISTRY[kind_name].build(arguments, Path(worktree), config, job_id)


def wall_limit(kind_name, arguments):
    """Seconds the worker lets the process group live: emulator adds soak and a grace period."""
    if kind_name != "emulator":
        return arguments["timeout"]
    return arguments["timeout"] + arguments["soak"] + arguments["hold_after_marker"] + RUNNER_GRACE_SECONDS


def cache_inputs(kind_name, arguments, worktree, config):
    """Hashes of input files named by the job (NRO sha256, zip size and mtime)."""
    inputs = {}
    nro = Path(worktree) / arguments.get("nro", "")
    if arguments.get("nro") and nro.is_file():
        from tq_parsers import sha256_of
        inputs["nro_sha256"] = sha256_of(nro)
    if arguments.get("zip"):
        try:
            inputs["zip_stat"] = args.file_stat_text(config.path("zip", arguments["zip"]))
        except OSError:
            inputs["zip_stat"] = "unavailable"
    if kind_name == "emulator" and arguments.get("sdmc"):
        try:
            ini = effective_ini(config.path("sdmc", arguments["sdmc"]), Path(worktree) / "build/emulator-sdcard")
            if ini is not None and ini.is_file() and not ini.is_symlink():
                with ini.open("rb") as stream:
                    inputs["ini_sha256"] = hashlib.sha256(stream.read(INI_LIMIT + 1)).hexdigest()
        except (OSError, ValueError):
            inputs["ini_sha256"] = "unavailable"
    return inputs


def is_cacheable(kind_name, arguments):
    """Emulator runs are cached only when the caller asked with cache=1."""
    return arguments.get("cache", True) if kind_name == "emulator" else True
