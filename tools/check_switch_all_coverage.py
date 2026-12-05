"""Verify every Switch/infra tools/check_*.py is discovered by check_switch_all.py."""
import sys
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
sys.path.insert(0, str(TOOLS))
import check_switch_all  # noqa: E402

REQUIRED_INFRA_CHECKS = (
    "check_determinism.py",
    "check_docker_config.py",
    "check_tq.py",
    "check_tq_artifact_guard.py",
    "check_tq_auto_restart.py",
    "check_tq_daemon_stale.py",
    "check_audio_compose.py",
    "check_m3_tone.py",
    "check_analyze_pcm.py",
    "check_ncat_inbox.py",
    "check_android_verify.py",
    "check_run_android_verify.py",
    "check_prepare_worktree.py",
)


def main():
    discovered = {c.path.name for c in check_switch_all.discover_checks()}
    missing = [name for name in REQUIRED_INFRA_CHECKS if name not in discovered]
    if missing:
        print(f"FAIL: unregistered Switch/infra checks: {', '.join(missing)}", file=sys.stderr)
        return 1
    print(f"check_switch_all coverage OK ({len(discovered)} discovered)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
