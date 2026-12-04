"""Idempotent file writing shared by install-local and install-service."""


def write_text_file(target, wanted, force=False):
    """Write `wanted` to `target`: created | unchanged | kept-edited | updated (only with `force`)."""
    if not target.exists():
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text(wanted)
        return "created"
    if target.read_text() == wanted:
        return "unchanged"
    if not force:
        return "kept-edited"
    target.write_text(wanted)
    return "updated"
