# Docker Configuration (SoT)

- **Context:** `docker-dev` (override with `SIMS2_DOCKER_CONTEXT`).
- **Emulator Compose:** `docker/switch/emulator/compose.yml` (`emulator` service:
  `sims2-switch-emulator`, `network_mode: none`, `TZ=America/Sao_Paulo`,
  non-root `${SIMS2_UID}:${SIMS2_GID}`, rw SD volume `${SIMS2_SDCARD_DIR}:/tmp/ryu/sdcard`).
- **Validation:** `python3 tools/check_docker_config.py`.

## Migration Status (`tools/*.py`)

- **Migrated to `compose.yml`:** `tools/build_switch.py` (`docker/switch/toolchain/compose.yml`, `build_nro` job `20261204-223806-ab154c` PASS).
- **Remaining `docker run` call sites (tracked):** `tools/run_switch_emulator.py`, `tools/build_switch_runtime.py`, `tools/build_switch_generated.py`, `tools/check_switch_m2_link.py`, `tools/check_switch_m3_memory_paths.py`, `tools/run_android_verify.py`, `tools/switch_toolchain.py` (probe).
