"""Check that the Switch documentation exists, has required content and no dead links."""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
README = ROOT / ".github" / "README.md"    # the fork's; GitHub shows it before the root one
UPSTREAM_README = "readme.md"               # upstream's, never edited here
DOCS_INDEX = ROOT / "docs" / "README.md"
SOURCE_OF_TRUTH = ROOT / "docs" / "sot" / "switch.md"
LINK_PATTERN = re.compile(r"\]\(([^)#\s]+)(?:#[^)]*)?\)")
README_REQUIRED = ("Nintendo Switch", "tools/build_switch_runtime.py", "tools/check_switch_all.py",
                   "experimental", "github.com/phys-winner/pc_decomp_ts2", "../readme.md")
INDEX_REQUIRED = ("sot/switch.md", "2026-12-03-nintendo-switch-port-design.md",
                  "2026-12-03-switch-launcher-design.md", "2026-12-03-nintendo-switch-m0-m1.md",
                  "adr/0001-switch-emulator-acceptance.md",
                  "adr/0006-switch-audio-facts.md",
                  "sot/switch.md#ini-startup-gate",
                  "sot/switch-java-port-map.md#runtime-input-probe-and-replay",
                  "2026-12-04-switch-m2-spike.md", "2026-12-04-switch-m2-spike-design.md",
                  "2026-12-04-switch-m3-host-runtime.md",
                  "2026-12-04-switch-m3-host-runtime-design.md",
                  "sot/switch-java-port-rules.md", "sot/switch-java-port-map.md", "sot/test-queue.md")
ADR_INDEX = ROOT / "docs" / "adr" / "README.md"
ADR_INDEX_REQUIRED = ("0002-switch-m2-window-facts.md", "0003-switch-m2-hardware-gate.md",
                      "0004-switch-m3-host-runtime-facts.md")
SOT_REQUIRED = ("VOID_GUEST_BASE", "guest_mem", "page_pool", "title-takeover",
                "NOT verified", "third-party",
                # Android-visible behaviour change from routing memory.c through guest_mem.
                "MEM_DECOMMIT of a mapped file view", "ERROR_INVALID_ADDRESS",
                "heap page release is unchanged",
                # M2 spike status labels.
                "M2 spike, not playable", "EMULATOR-ONLY", "PENDING OWNER",
                "sims2.ini", "sims2-status.txt", "SIMS2_SWITCH_STARTUP_BLOCKED",
                # M3 status labels.
                "M3 spike, not playable", "--sdmc", "chunk", "Android NDK identity: NOT RUN",
                # Test queue pointer and daemon start command.
                "test-queue.md", "tools/tq.py ensure-daemon", "Running under each CLI")
TEST_QUEUE_DOC = ROOT / "docs" / "sot" / "test-queue.md"
TEST_QUEUE_REQUIRED = ("## 10. Running under each CLI", "daemon runs outside agent sandboxes", "install-service",
                       "ensure-daemon", "daemon_stale", "status --line", "watch --max-seconds 1700", "Monitor",
                       "wait ID --timeout 100", "print-config --cli", "install-local --cli",
                       "OFFICIAL", "UNVERIFIED", "https://code.claude.com/docs/en/", "writable_roots",
                       "/tasks", "/agents", "systemctl --user daemon-reload")
# Phrases that were true before M3 and must not survive in the source of truth.
SOT_FORBIDDEN = ("NOT RUN (owner keys not supplied)", "is not a runnable image",
                 "one handle per page", "no Switch backend yet", "not yet wired to libnx")


def read_required(path):
    assert path.is_file(), "missing " + str(path.relative_to(ROOT))
    return path.read_text(encoding="utf-8")


def assert_contains(text, needles, label):
    missing = [needle for needle in needles if needle not in text]
    assert not missing, "%s lacks: %s" % (label, ", ".join(missing))


def assert_lacks(text, phrases, label):
    stale = [phrase for phrase in phrases if phrase in text]
    assert not stale, "%s still contains stale text: %s" % (label, ", ".join(stale))


def assert_links_resolve(path, text):
    for target in LINK_PATTERN.findall(text):
        if "://" in target or target.startswith("mailto:"):
            continue
        resolved = (path.parent / target).resolve()
        assert resolved.exists(), "%s links to missing %s" % (path.name, target)


def check_doc(path, required, label, check_links=True, forbidden=()):
    text = read_required(path)
    assert_contains(text, required, label)
    if forbidden:
        assert_lacks(text, forbidden, label)
    if check_links:
        assert_links_resolve(path, text)


UNVERIFIED_PRESCRIPTION_RE = re.compile(
    r"(must\s+not\s+be\s+applet|title[- ]takeover(?:\s*\([^)]*\))?\s+only)",
    re.IGNORECASE,
)


def assert_no_unsourced_mode_prescriptions():
    sot_dir = ROOT / "docs" / "sot"
    for md_path in sorted(sot_dir.glob("*.md")):
        for lineno, line in enumerate(md_path.read_text(encoding="utf-8").splitlines(), 1):
            if UNVERIFIED_PRESCRIPTION_RE.search(line):
                lower = line.lower()
                assert "hipotese" in lower or "hypothesis" in lower, (
                    "%s:%d prescribes unverified launch/memory mode without 'hipotese'/'hypothesis': %s"
                    % (md_path.relative_to(ROOT), lineno, line.strip())
                )


def assert_upstream_readme_is_apart():
    """The root readme keeps upstream's name, so a merge never touches the fork's README."""
    names = {path.name for path in ROOT.iterdir() if path.name.lower() == "readme.md"}
    assert names == {UPSTREAM_README}, "the root must hold only upstream's %s, found %s" % (UPSTREAM_README, sorted(names))


def main():
    assert_upstream_readme_is_apart()
    specs = (
        (README, README_REQUIRED, ".github/README.md", True, ()),
        (DOCS_INDEX, INDEX_REQUIRED, "docs/README.md", True, ()),
        (ADR_INDEX, ADR_INDEX_REQUIRED, "docs/adr/README.md", True, ()),
        (SOURCE_OF_TRUTH, SOT_REQUIRED, "docs/sot/switch.md", True, SOT_FORBIDDEN),
        (TEST_QUEUE_DOC, TEST_QUEUE_REQUIRED, "docs/sot/test-queue.md", False, ()),
    )
    for path, required, label, check_links, forbidden in specs:
        check_doc(path, required, label, check_links, forbidden)
    assert_no_unsourced_mode_prescriptions()
    print("switch docs OK")


if __name__ == "__main__":
    try:
        main()
    except AssertionError as error:
        sys.exit("FAIL: %s" % error)
