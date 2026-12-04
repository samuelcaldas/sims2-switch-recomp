"""Host smoke checks for the CLI-facing commands of tools/tq.py, run by check_tq.py in a throw-away repo."""
import json
import subprocess
import sys
from pathlib import Path

TQ = [sys.executable, str(Path(__file__).resolve().parent / "tq.py")]
EXPECTED = {"claude": 3, "codex": 4, "agy": 4}


def files_under(directory):
    return sorted(str(path.relative_to(directory)) for path in Path(directory).rglob("*") if path.is_file())


def run_tq(directory, home, environment, *arguments):
    done = subprocess.run(TQ + list(arguments), cwd=directory, capture_output=True, text=True,
                          env=dict(environment, HOME=str(home)))
    return done.returncode, done.stdout


def make_repo(directory):
    for command in (["init", "-q"], ["-c", "user.name=t", "-c", "user.email=t@t", "commit", "-q", "--allow-empty", "-m", "i"]):
        subprocess.run(["git", "-C", str(directory)] + command, check=True, capture_output=True)


def check_install_local(expect, directory, home, environment):
    for cli, count in EXPECTED.items():
        code, output = run_tq(directory, home, environment, "install-local", "--cli", cli)
        expect(code == 0 and len(json.loads(output)) == count, "install-local --cli %s: %s" % (cli, output[-200:]))
    code, output = run_tq(directory, home, environment, "install-local")
    expect(set(json.loads(output).values()) == {"unchanged"}, "install-local not idempotent: " + output[-200:])


def check_prints_only(expect, directory, home, environment):
    before = files_under(directory) + files_under(home)
    for cli in EXPECTED:
        code, output = run_tq(directory, home, environment, "print-config", "--cli", cli)
        expect(code == 0 and "Setting: [" in output, "print-config %s: %r" % (cli, output[-200:]))
    code, unit = run_tq(directory, home, environment, "install-service")
    expect(code == 0 and "ExecStart=" in unit and "systemctl --user enable --now sims2-tq" in unit, "install-service text")
    expect(files_under(directory) + files_under(home) == before, "print-config/install-service wrote files")


def smoke_cli_commands(expect, directory, home, environment):
    make_repo(directory)
    check_prints_only(expect, directory, home, environment)
    check_install_local(expect, directory, home, environment)
