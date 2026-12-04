"""Everything a command needs: store, main checkout, settings, config (loaded fresh per use)."""
import os
from dataclasses import dataclass
from pathlib import Path

from tq_config import Config, DEFAULT_DOCUMENT
from tq_paths import main_checkout
from tq_store import Store

DEFAULT_DOCKER_CONTEXT = "docker-dev"
DEFAULT_LOG_BYTES = 50 * 1024 * 1024
TOOLS_DIRECTORY = Path(__file__).resolve().parent


@dataclass(frozen=True)
class Settings:
    docker_context: str
    heavy: int
    emulator: int
    light: int
    allow_overlap: bool
    max_load: float
    log_max_bytes: int


def settings_from(environ):
    return Settings(
        docker_context=environ.get("SIMS2_DOCKER_CONTEXT", DEFAULT_DOCKER_CONTEXT),
        heavy=int(environ.get("TQ_LIMIT_HEAVY", 1)),
        emulator=int(environ.get("TQ_LIMIT_EMULATOR", 1)),
        light=int(environ.get("TQ_LIMIT_LIGHT", 4)),
        allow_overlap=environ.get("TQ_ALLOW_OVERLAP") == "1",
        max_load=float(environ.get("TQ_MAX_LOAD", os.cpu_count() or 1)),
        log_max_bytes=int(environ.get("TQ_LOG_MAX_BYTES", DEFAULT_LOG_BYTES)))


class Context:
    def __init__(self, store, main, environ):
        self.store = store
        self.main = main
        self.environ = environ
        self.settings = settings_from(environ)

    @property
    def config(self):
        path = self.store.root / "config.json"
        document = self.store.read_json(path) if path.is_file() else DEFAULT_DOCUMENT
        return Config(document, self.environ)

    def ensure_config_file(self):
        path = self.store.root / "config.json"
        if not path.is_file():
            self.store.write_json(path, DEFAULT_DOCUMENT)


def make_context(main, root, environ):
    """Build a Context; `root` of None means `<main>/build/queue`."""
    queue_root = Path(root) if root else Path(main) / "build" / "queue"
    return Context(Store(queue_root), Path(main), environ)


def context_from_environment(environ, start):
    """Context for the CLI: TQ_MAIN_CHECKOUT and TQ_ROOT override discovery."""
    main = Path(environ["TQ_MAIN_CHECKOUT"]) if environ.get("TQ_MAIN_CHECKOUT") else main_checkout(start)
    return make_context(main, environ.get("TQ_ROOT"), environ)
