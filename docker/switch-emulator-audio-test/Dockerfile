FROM sims2-switch-emulator:latest

USER root
RUN apt-get update && apt-get install -y --no-install-recommends \
    pulseaudio \
    pulseaudio-utils \
    libasound2-plugins \
    && rm -rf /var/lib/apt/lists/*
