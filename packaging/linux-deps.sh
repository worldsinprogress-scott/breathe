#!/usr/bin/env bash
set -euo pipefail
sudo apt-get update
sudo apt-get install -y build-essential libgl1-mesa-dev libegl1-mesa-dev libxkbcommon-dev \
  libxkbcommon-x11-0 libxcb-cursor0 libxcb-icccm4 libxcb-keysyms1 libxcb-image0 libxcb-render-util0 \
  libx11-xcb1 libxcb-xinerama0 libxcb-randr0 libxcb-shape0 libxcb-sync1 libxcb-xfixes0 libfontconfig1 \
  libdbus-1-3 libpulse0 libwayland-client0 libwayland-egl1 libwayland-cursor0 libxrender1 libsm6 \
  libice6 libxcb-glx0 libgtk-3-0 libxext6 libopengl0 libfuse2t64 patchelf file xvfb xauth curl
