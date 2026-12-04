"""Pure scheduling: which queued job may start now, given resource classes and load."""
from dataclasses import dataclass


@dataclass(frozen=True)
class Limits:
    heavy: int
    emulator: int
    light: int
    allow_overlap: bool
    max_load: float


@dataclass(frozen=True)
class Pick:
    identifier: object
    deferred_for_load: list


def count_class(running, resource):
    return sum(1 for job in running if job["resource"] == resource)


def limit_of(limits, resource):
    return {"heavy": limits.heavy, "emulator": limits.emulator, "light": limits.light}[resource]


def overlap_blocked(job, running, limits):
    if limits.allow_overlap:
        return False
    rival = {"heavy": "emulator", "emulator": "heavy"}.get(job["resource"])
    return rival is not None and count_class(running, rival) > 0


def has_capacity(job, running, limits):
    free = count_class(running, job["resource"]) < limit_of(limits, job["resource"])
    return free and not overlap_blocked(job, running, limits)


def ordered(queued):
    """Highest priority first, then submission (id) order."""
    return sorted(queued, key=lambda job: (-job["priority"], job["id"]))


def pick_next(queued, running, limits, load):
    """Choose the next job to start; heavy jobs wait while `load` exceeds the limit."""
    deferred = []
    for job in ordered(queued):
        if not has_capacity(job, running, limits):
            continue
        if job["resource"] == "heavy" and load > limits.max_load:
            deferred.append(job["id"])
            continue
        return Pick(job["id"], deferred)
    return Pick(None, deferred)
