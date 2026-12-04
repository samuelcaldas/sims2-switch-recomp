"""Owner configuration: aliases for private paths. Job files and logs only ever carry aliases."""
import os
from pathlib import Path

from tq_errors import InvalidInput

SECTIONS = ("keys", "sdmc", "zip")
DEFAULT_ALIAS = "default"
KEYS_ENVIRONMENT = "TQ_KEYS_DIR"
DEFAULT_DOCUMENT = {"keys": {}, "sdmc": {}, "zip": {}}


class Config:
    """Maps `section:alias` to a real path. `keys.default` may come from env TQ_KEYS_DIR."""

    def __init__(self, document, environ=None):
        self.document = document
        self.environ = os.environ if environ is None else environ

    def entries(self):
        """Yield (section, alias, path_text) for every configured alias."""
        for section in SECTIONS:
            for alias, path in self.document.get(section, {}).items():
                if path:
                    yield section, alias, str(path)
        fallback = self.environ.get(KEYS_ENVIRONMENT)
        if fallback and not self.document.get("keys", {}).get(DEFAULT_ALIAS):
            yield "keys", DEFAULT_ALIAS, fallback

    def has(self, section, alias):
        return any(entry[:2] == (section, alias) for entry in self.entries())

    def path(self, section, alias):
        """Real path of the alias; raise InvalidInput when unknown."""
        for found_section, found_alias, path in self.entries():
            if (found_section, found_alias) == (section, alias):
                return Path(path)
        raise InvalidInput("unknown alias %s:%s (set it in build/queue/config.json)" % (section, alias))

    def redactions(self):
        """(real path text, '<section:alias>') pairs, longest path first, for log scrubbing."""
        pairs = [(path, "<%s:%s>" % (section, alias)) for section, alias, path in self.entries()]
        return sorted(pairs, key=lambda pair: len(pair[0]), reverse=True)
