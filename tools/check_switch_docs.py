"""Check that the Switch documentation exists, has required content and no dead links."""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
README = ROOT / "README.md"
DOCS_INDEX = ROOT / "docs" / "README.md"
SOURCE_OF_TRUTH = ROOT / "docs" / "sot" / "switch.md"
LINK_PATTERN = re.compile(r"\]\(([^)#\s]+)(?:#[^)]*)?\)")
README_REQUIRED = ("Nintendo Switch", "tools/build_switch.py", "tools/check_switch_all.py",
                   "NOT playable")
INDEX_REQUIRED = ("sot/switch.md", "2026-12-03-nintendo-switch-port-design.md",
                  "2026-12-03-switch-launcher-design.md", "2026-12-03-nintendo-switch-m0-m1.md",
                  "adr/0001-switch-emulator-acceptance.md",
                  "2026-12-04-switch-m2-spike.md", "2026-12-04-switch-m2-spike-design.md",
                  "sot/switch-java-port-rules.md", "sot/switch-java-port-map.md", "sot/test-queue.md")
ADR_INDEX = ROOT / "docs" / "adr" / "README.md"
ADR_INDEX_REQUIRED = ("0002-switch-m2-window-facts.md", "0003-switch-m2-hardware-gate.md")
SOT_REQUIRED = ("VOID_GUEST_BASE", "guest_mem", "page_pool", "title-takeover",
                "NOT verified", "third-party",
                # Android-visible behaviour change from routing memory.c through guest_mem.
                "MEM_DECOMMIT of a mapped file view", "ERROR_INVALID_ADDRESS",
                "heap page release is unchanged",
                # M2 spike status labels.
                "M2 spike, not playable", "EMULATOR-ONLY", "PENDING OWNER",
                # Test queue pointer and daemon start command.
                "test-queue.md", "tools/tq.py ensure-daemon")


def read_required(path):
    assert path.is_file(), "missing " + str(path.relative_to(ROOT))
    return path.read_text(encoding="utf-8")


def assert_contains(text, needles, label):
    missing = [needle for needle in needles if needle not in text]
    assert not missing, "%s lacks: %s" % (label, ", ".join(missing))


def assert_links_resolve(path, text):
    for target in LINK_PATTERN.findall(text):
        if "://" in target or target.startswith("mailto:"):
            continue
        resolved = (path.parent / target).resolve()
        assert resolved.exists(), "%s links to missing %s" % (path.name, target)


def main():
    readme = read_required(README)
    assert_contains(readme, README_REQUIRED, "README.md")
    assert_links_resolve(README, readme)
    index = read_required(DOCS_INDEX)
    assert_contains(index, INDEX_REQUIRED, "docs/README.md")
    assert_links_resolve(DOCS_INDEX, index)
    adr_index = read_required(ADR_INDEX)
    assert_contains(adr_index, ADR_INDEX_REQUIRED, "docs/adr/README.md")
    assert_links_resolve(ADR_INDEX, adr_index)
    source = read_required(SOURCE_OF_TRUTH)
    assert_contains(source, SOT_REQUIRED, "docs/sot/switch.md")
    assert_links_resolve(SOURCE_OF_TRUTH, source)
    print("switch docs OK")


if __name__ == "__main__":
    try:
        main()
    except AssertionError as error:
        sys.exit("FAIL: %s" % error)
