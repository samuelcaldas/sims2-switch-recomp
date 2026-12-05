# Docker Configuration (SoT)

- **Context:** `docker-dev` (override with `SIMS2_DOCKER_CONTEXT`).
- **Emulator Compose:** `docker/switch/emulator/compose.yml` (`emulator` service:
  `sims2-switch-emulator`, `network_mode: none`, `TZ=America/Sao_Paulo`,
  non-root `${SIMS2_UID}:${SIMS2_GID}`, rw SD volume `${SIMS2_SDCARD_DIR}:/tmp/ryu/sdcard`).
- **Validation:** `python3 tools/check_docker_config.py`.

## Migration Status (`tools/*.py`)

- **Migrated to `compose.yml` (8/8):** `tools/build_switch.py`, `tools/check_switch_m2_link.py`, `tools/check_switch_m3_memory_paths.py`, `tools/build_switch_generated.py`, `tools/build_switch_runtime.py`, `tools/run_switch_emulator.py`, `tools/switch_toolchain.py`, `tools/run_android_verify.py`.
- **Remaining `docker run` call sites:** 0 (enforced by `tools/check_docker_config.py`).
- **Hardening (`check_docker_config.py`):** Validates via `docker compose config --format json` that every service has `network_mode: none` and `user` mapped; reports `SKIPPED:` when the Docker context is unreachable.
