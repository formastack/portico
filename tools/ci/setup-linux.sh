#!/usr/bin/env bash
# Use the same compiler and shader toolchain as the checked-out Optics SDK.
set -euo pipefail
bash ../optics/tools/ci/setup-linux.sh "$@"
if [[ $1 != cross ]]; then
  sudo apt-get install -y --no-install-recommends libwayland-dev wayland-protocols \
    libxkbcommon-dev libsystemd-dev dbus-daemon libpipewire-0.3-dev
fi
