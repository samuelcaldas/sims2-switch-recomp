# Switch emulator acceptance image: Ryujinx under Xvfb with Mesa llvmpipe
# software rendering. Keys/firmware are never baked in; they are mounted
# read-only at run time by tools/run_switch_emulator.py.
#
# PROVENANCE WARNING: the default URL is a third-party Ryujinx build
# (ADEMOLA200/Ryujinx-Canary-Builds); the original Ryujinx repository is no
# longer available. The owner must vet this binary. See
# docs/adr/0001-switch-emulator-acceptance.md.
# Base digest pulled 2026-12-03 from ubuntu:24.04.
FROM ubuntu:24.04@sha256:168a88cc61bdd95c8f871e3903d4e0a525e340c2b28a70dadd6d1503ecc7c391

ENV DEBIAN_FRONTEND=noninteractive \
    TZ=America/Sao_Paulo \
    LC_ALL=C.UTF-8 \
    LIBGL_ALWAYS_SOFTWARE=1 \
    GALLIUM_DRIVER=llvmpipe

RUN apt-get update && apt-get install -y --no-install-recommends \
    ca-certificates curl tar tzdata procps xvfb \
    libgl1 libgl1-mesa-dri libglx-mesa0 libvulkan1 mesa-vulkan-drivers \
    libsdl2-2.0-0 libicu74 libfontconfig1 libx11-6 libxrandr2 libxi6 libxcursor1 \
 && rm -rf /var/lib/apt/lists/*

ARG RYUJINX_VERSION=1.3.31
ARG RYUJINX_URL=https://github.com/ADEMOLA200/Ryujinx-Canary-Builds/releases/download/${RYUJINX_VERSION}/ryujinx-canary-${RYUJINX_VERSION}-linux_x64.tar.gz
ARG RYUJINX_SHA256=94c9352bd86bd6b7c24af8d440f7ecf62b672027efc3e71f3bd87bf13bd371cf

RUN set -eu \
 && curl -fsSL --retry 3 "${RYUJINX_URL}" -o /tmp/ryujinx.tar.gz \
 && echo "${RYUJINX_SHA256}  /tmp/ryujinx.tar.gz" | sha256sum -c - \
 && mkdir -p /opt/ryujinx \
 && tar -xzf /tmp/ryujinx.tar.gz -C /opt/ryujinx --strip-components=1 \
 && rm -f /tmp/ryujinx.tar.gz \
 && test -x /opt/ryujinx/Ryujinx

ENV PATH="/opt/ryujinx:${PATH}"

RUN useradd -m -u 10001 emulator
USER emulator
WORKDIR /home/emulator

HEALTHCHECK NONE
