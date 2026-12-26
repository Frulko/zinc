#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
if [ "$(uname -s)" != Linux ] || ! command -v xvfb-run >/dev/null || ! command -v xauth >/dev/null ||
   [ ! -f /usr/include/X11/Xlib.h ]; then
  echo "skip x11_soft (needs Linux, Xlib headers, xvfb-run and xauth)"
  exit 0
fi
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
unset ZINC_FRAMES
c++ -std=c++17 -Iruntime/include tests/native/x11_soft.cpp -lX11 -o "$tmp/test"
xvfb-run -a -s '-noreset -screen 0 320x240x24' "$tmp/test"
