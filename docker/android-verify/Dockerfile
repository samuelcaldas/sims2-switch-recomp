# Pinned Android verification environment for Linux host checks.
FROM ubuntu:24.04@sha256:c35e29c9450151419d9448b0fd75374fec4fff364a27f176fb458d472dfc9e54

ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
    ca-certificates clang curl git python3 qemu-user unzip \
    && rm -rf /var/lib/apt/lists/*

# Android NDK r27c (27.2.12479018) from official Google repository.
ARG NDK_URL=https://dl.google.com/android/repository/android-ndk-r27c-linux.zip
ARG NDK_SHA256=59c2f6dc96743b5daf5d1626684640b20a6bd2b1d85b13156b90333741bad5cc
RUN curl -fsSL "${NDK_URL}" -o /tmp/ndk.zip \
    && echo "${NDK_SHA256}  /tmp/ndk.zip" | sha256sum -c - \
    && unzip -q /tmp/ndk.zip -d /opt \
    && rm -f /tmp/ndk.zip

ENV ANDROID_NDK_HOME=/opt/android-ndk-r27c
ENV PATH="${ANDROID_NDK_HOME}/toolchains/llvm/prebuilt/linux-x86_64/bin:${PATH}"
WORKDIR /repo
