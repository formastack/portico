#!/usr/bin/env bash
# Smoke-test a staged Linux or MSYS2 desktop install, including a platform-only SDK.
set -euo pipefail
build_dir=${1:-build}
optics_build=${2:-../optics/build}
CC=${CC:-cc}
CXX=${CXX:-c++}
STAGE="$(mktemp -d)"
trap 'rm -rf "$STAGE"' EXIT
project_version() {
  meson introspect --projectinfo "$1" | python3 -c 'import json, sys; print(json.load(sys.stdin)["version"])'
}
root="$(cd "$(dirname "$0")/../.." && pwd)"
meson install -C "$build_dir" --destdir="$STAGE/root" --quiet
version=$(project_version "$build_dir")
components=$(PYTHONPATH="$root/tests/project" python3 -B -c '
from pathlib import Path
from meson_info import Build
import sys
print(" ".join(sorted(Build(Path(sys.argv[1])).modules)))
' "$build_dir")
read -ra modules <<< "$components"
PCDIR="$(dirname "$(find "$STAGE/root" -name portico.pc -print -quit)")"
LIBDIR="$(dirname "$PCDIR")"
INCDIR="$(dirname "$(dirname "$(find "$STAGE/root" -path '*/include/portico/portico.h' -print -quit)")")"
packages=(portico)
edges=()
for mod in "${modules[@]}"; do
  packages+=("portico-$mod")
  edges+=("portico:portico-$mod")
done

# An independent platform build must install, compile, link and run with no
# Optics checkout, SDK or pkg-config metadata available.
if [[ -f "$PCDIR/portico-render.pc" ]]; then
  meson install -C "$optics_build" --destdir="$STAGE/root" --quiet
  optics_version=$(project_version "$optics_build")
  packages+=(optics optics-gfx)
  edges+=(portico-render:portico-window portico-render:optics-gfx)
fi
if [[ -f "$PCDIR/portico-ui.pc" ]]; then
  packages+=(optics-text)
  edges+=(portico-ui:optics-gfx portico-ui:optics-text
          portico-app:portico-render portico-app:portico-ui)
fi

cd "$STAGE"
export PKG_CONFIG_PATH="$PCDIR"
pc_args=()
link_args=()
if [[ -n ${MSYSTEM:-} ]]; then
  # Relocate the .pc prefix from lib/pkgconfig and find DLLs in bin.
  pc_args+=(--define-prefix)
  export PATH="${INCDIR%/*}/bin:$PATH"
else
  # pkgconf inserts the sysroot verbatim, even when TMPDIR contains spaces.
  export PKG_CONFIG_SYSROOT_DIR=./root
  export LD_LIBRARY_PATH="$LIBDIR${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
  link_args+=("-Wl,-rpath,$LIBDIR")
fi
for package in "${packages[@]}"; do
  [[ -f "$PCDIR/$package.pc" ]] || { echo "Missing staged $package.pc" >&2; exit 1; }
  case "$package" in
    optics*) expected=$optics_version ;;
    portico*) expected=$version ;;
  esac
  pkg-config --print-errors --exact-version="$expected" "$package"
done
pkg-config --validate "${packages[@]}"

# Each component must reject a newer dependency even without the umbrella.
for edge in "${edges[@]}"; do
  consumer="${edge%:*}"
  dependency="${edge#*:}"
  sed 's/^Version:.*/Version: 999.0.0/' "$PCDIR/$dependency.pc" > "$dependency.pc"
  if PKG_CONFIG_PATH=".:$PCDIR" pkg-config --exists "$consumer"; then
    echo "$consumer accepted a mismatched $dependency" >&2
    exit 1
  fi
  rm "$dependency.pc"
done

# Compile the in-tree consumers with only the flags from the installed package.
if [[ -f "$PCDIR/optics.pc" ]]; then
  pkg-config "${pc_args[@]}" --cflags --libs optics > ./optics.rsp
  if grep -Eq '(^|[[:space:]])(-lportico_|-DPORTICO_)' ./optics.rsp; then
    echo "Optics must remain usable without Portico" >&2
    exit 1
  fi
  rm "$PCDIR/optics.pc" "$INCDIR/optics/optics.h"
fi

c_args=(-std=c23 -Wall -Wextra -Werror -I"$root/tests/support")
for mod in window audio gamepad; do
  [[ -f "$PCDIR/portico-$mod.pc" ]] || continue
  pkg-config "${pc_args[@]}" --cflags --libs "portico-$mod" > ./module.rsp
  if grep -Eq '(^|[[:space:]])(-loptics_|-DOPTICS_)' ./module.rsp; then
    echo "portico-$mod must remain usable without Optics" >&2
    exit 1
  fi
  cat > ./module.c <<SRC
#include <portico/$mod.h>
int main(void) {
    return portico_${mod}_version_number() != PORTICO_${mod^^}_VERSION_NUMBER;
}
SRC
  "$CC" "${c_args[@]}" ./module.c @module.rsp "${link_args[@]}" -o ./module
  ./module
done

pkg-config "${pc_args[@]}" --cflags --libs portico > ./portico.rsp
"$CC" "${c_args[@]}" -D_POSIX_C_SOURCE=200809L -c "$root/tests/support/optics_test.c" -o ./harness.o
IFS=. read -r major minor patch <<< "$version"
"$CC" "${c_args[@]}" -DPORTICO_PROJECT_VERSION_MAJOR="$major" \
  -DPORTICO_PROJECT_VERSION_MINOR="$minor" -DPORTICO_PROJECT_VERSION_PATCH="$patch" \
  "$root/tests/portico/test_version_lockstep.c" ./harness.o @portico.rsp \
  "${link_args[@]}" -o ./version
./version

"$CXX" -std=c++23 -Wall -Wextra -Wno-missing-field-initializers -Wpedantic -Werror \
  "$root/tests/portico/test_portico_cpp23.cpp" @portico.rsp "${link_args[@]}" -o ./cpp23
./cpp23

if [[ -f "$PCDIR/portico-ui.pc" ]]; then
  "$CC" "${c_args[@]}" "$root/tests/portico/test_portico_facade.c" ./harness.o \
    @portico.rsp "${link_args[@]}" -o ./facade
  ./facade

  # Motion must remain usable without linking either SDK.
  "$CC" "${c_args[@]}" -I"$INCDIR" "$root/libs/ui/tests/test_motion.c" ./harness.o -lm -o ./motion
  ./motion
fi
