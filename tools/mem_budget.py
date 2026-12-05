#!/usr/bin/env python3
"""Reproducible memory budget breakdown for the Switch M3 NRO."""
from __future__ import annotations

import json

MIB = 1024 * 1024

COMPONENTS_MIB = {
    "backing_pool": 768.0,
    "host_malloc_nro_and_heap_est": 800.0,  # ~839 MB observed in hardware log
    "game_thread_stack": 64.0,
    "framebuffer_1280x720_rgba_double": round((1280 * 720 * 4 * 2) / MIB, 2),
}


def compute_budget() -> dict[str, object]:
    total_mib = round(sum(COMPONENTS_MIB.values()), 2)
    return {
        "components_mib": COMPONENTS_MIB,
        "total_predicted_mib": total_mib,
        "switch_limits_mib": {
            "applet_mode": "sem fonte (nao medido em hardware neste repo)",
            "title_takeover": "sem fonte (nao medido em hardware neste repo)",
        },
    }


def main() -> int:
    print(json.dumps(compute_budget(), indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
