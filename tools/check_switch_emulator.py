"""Check Switch emulator runner input validation (no emulator or Docker needed)."""
import os
import re
import stat
import subprocess
import sys
import tempfile
import time
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
RUNNER = TOOLS / "run_switch_emulator.py"
SECRET = "SECRETMARKER"
EXIT_INVALID_INPUT = 2
VALID_TIMEOUT = 30
DOCKERFILE = TOOLS.parent / "docker" / "switch" / "emulator" / "Dockerfile"
DIGEST_MARK = "@sha256:"

sys.path.insert(0, str(TOOLS))


def make_nro(root):
    nro = root / "app.nro"
    nro.write_bytes(b"\0" * 16 + b"NRO0")
    return nro


def make_keys(root, name, readable=True):
    keys = root / name
    keys.mkdir()
    prod = keys / "prod.keys"
    prod.write_text("header_key = %s\n" % SECRET)
    if not readable:
        prod.chmod(0)
    return keys


def invalid_cases(root):
    nro = make_nro(root)
    good = make_keys(root, "good")
    empty = root / "empty"
    empty.mkdir()
    return {
        "missing keys dir": (nro, root / "absent", VALID_TIMEOUT),
        "empty keys dir": (nro, empty, VALID_TIMEOUT),
        "unreadable prod.keys": (nro, make_keys(root, "locked", readable=False), VALID_TIMEOUT),
        "missing nro": (root / "absent.nro", good, VALID_TIMEOUT),
        "zero timeout": (nro, good, 0),
    }


def check_validate_inputs(cases):
    import run_switch_emulator
    for label, (nro, keys, timeout) in cases.items():
        try:
            run_switch_emulator.validate_inputs(nro, keys, timeout)
        except ValueError as error:
            assert SECRET not in str(error), "%s: key contents leaked" % label
            continue
        raise AssertionError("%s: validate_inputs accepted invalid input" % label)


def check_cli_exit_codes(cases):
    for label, (nro, keys, timeout) in cases.items():
        result = subprocess.run([sys.executable, str(RUNNER), "--nro", str(nro),
                                 "--keys", str(keys), "--timeout", str(timeout)],
                                capture_output=True, text=True)
        assert result.returncode == EXIT_INVALID_INPUT, \
            "%s: exit %d, expected %d" % (label, result.returncode, EXIT_INVALID_INPUT)
        assert SECRET not in result.stdout + result.stderr, "%s: key contents leaked" % label


def check_base_image_pinned():
    from_lines = [line for line in DOCKERFILE.read_text().splitlines() if line.startswith("FROM ")]
    assert from_lines, "no FROM line in %s" % DOCKERFILE
    for line in from_lines:
        assert DIGEST_MARK in line, "base image not pinned by digest: %s" % line


class FakeSource:
    """Non-blocking LineSource: yields items in order, then EOF. TIMEOUT items advance the clock."""

    def __init__(self, items, tick_on_timeout=False, then=None):
        self.items = list(items)
        self.then = then
        self.now = 0.0
        self.tick_on_timeout = tick_on_timeout

    def clock(self):
        if not self.tick_on_timeout:
            self.now += 1
        return self.now

    def next_line(self, wait_seconds):
        import run_switch_emulator as runner
        item = self.items.pop(0) if self.items else (self.then or runner.EOF)
        if item is runner.TIMEOUT and self.tick_on_timeout:
            self.now += 1
        return item


def heartbeats(count):
    return ["SIMS2_SWITCH_HEARTBEAT %d\n" % number for number in range(1, count + 1)]


def watch_fake(items, timeout, soak=0, then=None):
    import run_switch_emulator as runner
    source = FakeSource(items, tick_on_timeout=soak > 0, then=then)
    return runner.watch(source, timeout, "M", source.clock, soak)


def check_watch_marker_and_exit():
    import run_switch_emulator as runner
    assert watch_fake(["boot", "M"], 5) == 0, "marker not detected"
    assert watch_fake([runner.EOF], 5) == 4, "EOF without marker must return 4"
    assert watch_fake([], 3, then=runner.TIMEOUT) == 3, "endless TIMEOUT must return 3"


def check_watch_real_thread_timeout():
    import run_switch_emulator as runner
    read_fd, write_fd = os.pipe()
    source = runner.ThreadLineSource(os.fdopen(read_fd))
    started = time.monotonic()
    try:
        code = runner.watch(source, 0.2, "M")
        elapsed = time.monotonic() - started
    finally:
        os.close(write_fd)
        source.close()
    assert code == 3, "silent pipe must time out, got %d" % code
    assert elapsed < 2, "watch took %.2f s, expected under 2 s" % elapsed


def check_count_heartbeats():
    import run_switch_emulator as runner
    emulator_line = "00:00:02.369 |W| HLE.GuestThread.46 KernelSvc OutputDebugString: SIMS2_SWITCH_HEARTBEAT 3\n"
    lines = ["x SIMS2_SWITCH_HEARTBEAT 1", "SIMS2_SWITCH_HEARTBEAT 2", "", "SIMS2_SWITCH_HEARTBEAT",
             emulator_line, "OutputDebugString: x SIMS2_SWITCH_HEARTBEAT 4", "SIMS2_SWITCH_HEARTBEAT 5 trailing"]
    assert runner.count_heartbeats(lines) == 2, "bare lines and Ryujinx OutputDebugString lines count; others do not"


def check_soak():
    import run_switch_emulator as runner
    assert watch_fake(["M"] + heartbeats(8), 5, 10, runner.TIMEOUT) == 4, "8 of 9 must fail"
    assert watch_fake(["M"] + heartbeats(9), 5, 10, runner.TIMEOUT) == 0, "9 of 9 must pass"
    assert watch_fake(["M"] + heartbeats(3) + [runner.EOF], 5, 10) == 4, "EOF in soak must fail"


def check_hold_after_marker():
    import contextlib
    import io
    import run_switch_emulator as runner
    source = FakeSource(["M", "after marker\n"], tick_on_timeout=True, then=runner.TIMEOUT)
    output = io.StringIO()
    with contextlib.redirect_stdout(output):
        assert runner.watch(source, 5, "M", source.clock, hold_after_marker=3) == 0
    assert "after marker" in output.getvalue()
    source = FakeSource(["M", runner.EOF], tick_on_timeout=True)
    assert runner.watch(source, 5, "M", source.clock, hold_after_marker=3) == 4
    assert runner.parse_arguments(["--nro", "x", "--keys", "y", "--timeout", "5"]).hold_after_marker == 0
    try:
        runner.validate_options(None, 0, -1)
    except ValueError:
        pass
    else:
        raise AssertionError("negative hold must be rejected")


def check_log_tee():
    import run_switch_emulator as runner
    assert not runner.is_allowed_log_path(Path("/etc/x.log")), "log outside /tmp accepted"
    assert runner.is_allowed_log_path(Path("/tmp/switch-m2-x.log")), "log under /tmp rejected"


def check_zip_preflight():
    import switch_emulator_zip as zipcheck
    import contextlib
    import io
    from unittest import mock
    import run_switch_emulator as runner
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        ini = root / "sims2.ini"
        ini.write_text("[game]\ndata=zip\n")
        assert zipcheck.zip_required(root)
        stderr = io.StringIO()
        with mock.patch.object(runner, "validate_inputs"), mock.patch.object(runner, "run") as run:
            with contextlib.redirect_stderr(stderr):
                assert runner.main(["--nro", "fake", "--keys", "fake", "--timeout", "5", "--sdmc", str(root)]) == 2
        run.assert_not_called()
        assert "ZIP" in stderr.getvalue()
        try:
            zipcheck.validate_game_zip(root, None)
        except ValueError as error:
            assert "ZIP" in str(error)
        else:
            raise AssertionError("zip mode without ZIP must fail before the emulator starts")
        ini.write_text("[game]\ndata=zip\n[debug]\ncm_probe=true\n")
        assert not zipcheck.zip_required(root)
        ini.write_text("[game]\ndata=folder\n")
        assert not zipcheck.zip_required(root)
        ini.write_text("[game]\ndata=zip\ndata=invalid\n[debug]\ntone=1\ntone=false\n")
        assert zipcheck.zip_required(root), "invalid duplicates keep the last valid value"
        ini.write_text("[game]\ndata=zip\n[debug]\ntone=true\n")
        assert not zipcheck.zip_required(root), "tone probe bypasses ZIP"
        archive = root / "game.zip"
        archive.write_bytes(b"fixture")
        zipcheck.validate_game_zip(root, archive, required=True)
        archive.unlink()
        try:
            zipcheck.validate_game_zip(root, archive)
        except ValueError as error:
            assert "ZIP" in str(error)
        else:
            raise AssertionError("explicit missing ZIP must fail")
        try:
            zipcheck.validate_game_zip(root, None, required=True)
        except ValueError:
            pass
        else:
            raise AssertionError("explicit override must require ZIP")


def make_sdmc(root, name="sdmc"):
    game = root / name / "EP9" / "TSBin"
    game.mkdir(parents=True)
    (game / "Sims2EP9.exe").write_bytes(b"")
    (game / "ijl15.dll").write_bytes(b"")
    return root / name


def expect_value_error(label, call):
    try:
        call()
    except ValueError:
        return
    raise AssertionError("%s: accepted invalid sdmc" % label)


def check_validate_sdmc(root):
    import run_switch_emulator as runner
    outside_repo = root / "outside"
    outside_repo.mkdir()
    repo = TOOLS.parent
    runner.validate_sdmc(make_sdmc(outside_repo), repo)
    expect_value_error("missing directory", lambda: runner.validate_sdmc(root / "absent", repo))
    missing_dll = make_sdmc(outside_repo, "nodll")
    (missing_dll / "EP9" / "TSBin" / "ijl15.dll").unlink()
    expect_value_error("missing ijl15.dll", lambda: runner.validate_sdmc(missing_dll, repo))
    exe_dir = make_sdmc(outside_repo, "exedir")
    exe = exe_dir / "EP9" / "TSBin" / "Sims2EP9.exe"
    exe.unlink()
    exe.mkdir()
    expect_value_error("exe is a directory", lambda: runner.validate_sdmc(exe_dir, repo))
    linked = make_sdmc(outside_repo, "linked")
    exe = linked / "EP9" / "TSBin" / "Sims2EP9.exe"
    target = outside_repo / "real.exe"
    target.write_bytes(b"")
    exe.unlink()
    exe.symlink_to(target)
    expect_value_error("symlinked exe", lambda: runner.validate_sdmc(linked, repo))


def check_validate_sdmc_inside_repo(root):
    import run_switch_emulator as runner
    sdmc = make_sdmc(root, "inrepo")
    original = runner.is_git_ignored
    runner.is_git_ignored = lambda path, repo_root: True
    runner.validate_sdmc(sdmc, root)
    runner.is_git_ignored = lambda path, repo_root: False
    try:
        expect_value_error("not ignored inside repo", lambda: runner.validate_sdmc(sdmc, root))
    finally:
        runner.is_git_ignored = original
    real = TOOLS.parent / "tmp" / "check-sdmc-probe"
    assert runner.is_git_ignored(real, TOOLS.parent), "tmp/ expected to be git-ignored"


def check_sdmc_command_and_script():
    import run_switch_emulator as runner
    nro, keys = Path("/tmp/a.nro"), Path("/tmp/k")
    base = runner.docker_command("c", "i", "n", nro, keys)
    assert base == runner.docker_command("c", "i", "n", nro, keys, sdmc=None)
    assert base[-1] == runner.EMULATOR_SCRIPT == runner.emulator_script(False)
    command = runner.docker_command("c", "i", "n", nro, keys, sdmc=Path("/tmp/sd"))
    mounts = [arg for arg in command if arg.endswith(":/sdmc-game:ro")]
    assert mounts == ["/tmp/sd:/sdmc-game:ro"], mounts
    script = runner.emulator_script(True)
    for name in ("sims2.ini", "input.txt"):
        assert "/sdmc-game/" + name in script
        assert "/tmp/ryu/sdcard/switch/sims2/" + name in script
    assert "ln -sfn /sdmc-game /tmp/ryu/sdcard/switch/sims2/game" in script
    assert "mkdir -p /tmp/ryu/sdcard/switch/sims2/userdata /tmp/ryu/sdcard/switch/sims2/images" in script
    assert script.index("sdmc-game") < script.index("Ryujinx")
    assert command[-1] == script


def check_zip_mount():
    import run_switch_emulator as runner
    nro, keys, sdmc, archive = Path("/tmp/a.nro"), Path("/tmp/k"), Path("/tmp/sd"), Path("/tmp/game.zip")
    without = runner.docker_command("c", "i", "n", nro, keys, sdmc=sdmc)
    assert not [arg for arg in without if "sdmc-zip" in arg], "zip mounted without --zip"
    command = runner.docker_command("c", "i", "n", nro, keys, sdmc=sdmc, archive=archive)
    mounts = [arg for arg in command if arg.endswith(":/sdmc-zip/game.zip:ro")]
    assert mounts == ["/tmp/game.zip:/sdmc-zip/game.zip:ro"], mounts
    script = command[-1]
    assert "ln -sfn /sdmc-zip/game.zip /tmp/ryu/sdcard/switch/sims2/game.zip" in script
    assert script.index("sdmc-zip") < script.index("Ryujinx")
    with tempfile.TemporaryDirectory() as folder:
        root = Path(folder)
        good = root / "game.zip"
        good.write_bytes(b"PK")
        make_sdmc(root, "withindex")
        (root / "withindex" / runner.ZIP_INDEX).write_bytes(b"ZMI1")
        runner.validate_zip(good, root / "withindex")
        expect_value_error("zip without index", lambda: runner.validate_zip(good, make_sdmc(root, "noindex")))
        expect_value_error("missing zip", lambda: runner.validate_zip(root / "absent.zip", root / "withindex"))
        link = root / "link.zip"
        link.symlink_to(good)
        expect_value_error("symlinked zip", lambda: runner.validate_zip(link, root / "withindex"))


def check_runner_never_reads_files():
    source = RUNNER.read_text()
    assert len(re.findall(r"(?<![\w.])open\(", source)) == 1, "runner must open only the log file"
    for forbidden in ("read_bytes", "read_text"):
        assert forbidden not in source, "runner uses %s" % forbidden


def check_screenshot_option():
    import run_switch_emulator as runner
    expect_value_error("screenshot outside .playwright-mcp",
                       lambda: runner.validate_screenshot(Path("/tmp/outside.png"), runner.REPO_ROOT))
    runner.validate_screenshot(runner.REPO_ROOT / ".playwright-mcp" / "shot.png", runner.REPO_ROOT)
    script = runner.emulator_script(False, False, True, fbdir="/sdcard-host/.fb")
    assert "-fbdir /sdcard-host/.fb" in script, "emulator_script missing -fbdir: %s" % script


def check_screenshot_frame_option():
    import run_switch_emulator as runner
    expect_value_error("negative screenshot_frame",
                       lambda: runner.validate_options(None, 0, 0, -1))
    parsed = runner.parse_arguments([
        "--nro", "a.nro", "--keys", "k", "--timeout", "10",
        "--screenshot", ".playwright-mcp/x.png", "--screenshot-frame", "600",
    ])
    assert parsed.screenshot_frame == 600, parsed.screenshot_frame
    seen = []
    source = FakeSource(["SIMS2_SWITCH_BOOT_OK", "SIMS2_SWITCH_PRESENT frame=300",
                         "SIMS2_SWITCH_PRESENT frame=600", "SIMS2_SWITCH_PRESENT frame=600"],
                        then=runner.EOF)
    code = runner.watch(source, 5, "SIMS2_SWITCH_BOOT_OK", source.clock,
                        hold_after_marker=10, on_line=seen.append)
    assert code == 4, code
    assert "SIMS2_SWITCH_PRESENT frame=600\n" in seen or "SIMS2_SWITCH_PRESENT frame=600" in seen, seen


def check_quiet_container():
    """E8: Ryujinx finds a writable log directory and an SDL audio driver that opens without a sound card."""
    import run_switch_emulator as runner
    script = runner.emulator_script(False)
    # Ryujinx first tries the relative path Ryujinx/Logs: the working directory must be one the user can write.
    assert "cd /tmp/ryu; " in script, script
    assert script.index("cd /tmp/ryu; ") < script.index("Xvfb"), script
    compose = runner.EMULATOR_COMPOSE.read_text(encoding="utf-8")
    emulator_service = compose.split("emulator-audio:")[0]
    assert "SDL_AUDIODRIVER=dummy" in emulator_service, "the emulator service must use SDL's dummy audio driver"


def main():
    check_base_image_pinned()
    check_watch_marker_and_exit()
    check_watch_real_thread_timeout()
    check_count_heartbeats()
    check_soak()
    check_hold_after_marker()
    check_log_tee()
    check_zip_preflight()
    check_sdmc_command_and_script()
    check_quiet_container()
    check_zip_mount()
    check_screenshot_option()
    check_screenshot_frame_option()
    check_runner_never_reads_files()
    if os.geteuid() == 0:
        raise SystemExit("run as non-root: root ignores the unreadable prod.keys case")
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        check_validate_sdmc(root)
        check_validate_sdmc_inside_repo(root)
        cases = invalid_cases(root)
        try:
            check_validate_inputs(cases)
            check_cli_exit_codes(cases)
        finally:
            (root / "locked" / "prod.keys").chmod(stat.S_IRUSR | stat.S_IWUSR)
    print("switch emulator runner checks OK")


if __name__ == "__main__":
    main()
