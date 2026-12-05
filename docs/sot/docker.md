# Docker Configuration (SoT)

- **Context:** `docker-dev` (override with `SIMS2_DOCKER_CONTEXT`).
- **Emulator Compose:** `docker/switch/emulator/compose.yml` (`emulator` service:
  `sims2-switch-emulator`, `network_mode: none`, `TZ=America/Sao_Paulo`,
  non-root `${SIMS2_UID}:${SIMS2_GID}`, rw SD volume `${SIMS2_SDCARD_DIR}:/tmp/ryu/sdcard`).
- **Validation:** `python3 tools/check_docker_config.py`.
