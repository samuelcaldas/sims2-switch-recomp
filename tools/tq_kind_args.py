"""Argument validators for job kinds: every value is checked, normalised and never reaches a shell."""
import os
import re
from dataclasses import dataclass
from pathlib import Path

from tq_errors import InvalidInput

REQUIRED = object()
NAME = re.compile(r"^[A-Za-z0-9_]+$")
RELATIVE = re.compile(r"^[A-Za-z0-9_][A-Za-z0-9_./-]*$")
SCRIPT = re.compile(r"^check_[A-Za-z0-9_]+\.py$")
TRUE_WORDS, FALSE_WORDS = {"1", "true", "yes"}, {"0", "false", "no"}


@dataclass(frozen=True)
class ArgContext:
    worktree: Path
    config: object


@dataclass(frozen=True)
class ArgSpec:
    parse: object
    default: object = REQUIRED


def integer(low, high):
    def parse(value, context):
        try:
            number = int(value)
        except ValueError:
            raise InvalidInput("expected an integer, got %r" % value)
        if not low <= number <= high:
            raise InvalidInput("%r outside %d..%d" % (value, low, high))
        return number
    return parse


def boolean(value, context):
    if value.lower() in TRUE_WORDS:
        return True
    if value.lower() in FALSE_WORDS:
        return False
    raise InvalidInput("expected a boolean (1/0/true/false), got %r" % value)


def choice(*options):
    def parse(value, context):
        if value not in options:
            raise InvalidInput("%r is not one of %s" % (value, ", ".join(options)))
        return value
    return parse


def name(value, context):
    if not NAME.match(value):
        raise InvalidInput("invalid name %r" % value)
    return value


def check_script(value, context):
    if not SCRIPT.match(value):
        raise InvalidInput("script must match tools/check_*.py (file name only): %r" % value)
    if not (context.worktree / "tools" / value).is_file():
        raise InvalidInput("no such check script in the worktree: tools/%s" % value)
    return value


def relative_under(base, joined=False):
    """A relative path that stays under `<worktree>/<base>` after realpath resolution.

    With `joined` the value is relative to that base (e.g. switch/ sources) instead of the worktree."""
    def parse(value, context):
        if not RELATIVE.match(value):
            raise InvalidInput("not a safe relative path: %r" % value)
        allowed = (context.worktree / base).resolve()
        real = (context.worktree / base / value if joined else context.worktree / value).resolve()
        if real != allowed and allowed not in real.parents:
            raise InvalidInput("%r must stay under %s/" % (value, base))
        return value
    return parse


def alias(section):
    def parse(value, context):
        if not context.config.has(section, value):
            raise InvalidInput("unknown alias %s:%s (set it in build/queue/config.json)" % (section, value))
        return value
    return parse


def optional(parse):
    return ArgSpec(parse, None)


def normalize(schema, raw, context):
    """Apply defaults and validators; reject unknown or missing required arguments."""
    unknown = sorted(set(raw) - set(schema))
    if unknown:
        raise InvalidInput("unknown argument(s): %s" % ", ".join(unknown))
    result = {}
    for key, spec in schema.items():
        if key in raw:
            result[key] = spec.parse(raw[key], context)
        elif spec.default is REQUIRED:
            raise InvalidInput("missing required argument: %s" % key)
        else:
            result[key] = spec.default
    return result


def file_stat_text(path):
    """size:mtime of a file (cache-key input for large read-only data we never read)."""
    stat = os.stat(path)
    return "%d:%d" % (stat.st_size, stat.st_mtime_ns)
