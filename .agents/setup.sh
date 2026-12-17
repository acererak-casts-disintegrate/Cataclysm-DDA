#!/usr/bin/env bash
set -euo pipefail

SUDO=""
if [ "$(id -u)" -ne 0 ] && command -v sudo >/dev/null 2>&1; then
    SUDO="sudo"
fi

$SUDO env DEBIAN_FRONTEND=noninteractive apt-get update -qq
$SUDO env DEBIAN_FRONTEND=noninteractive apt-get install -y -qq --no-install-recommends \
    libncurses-dev \
    zlib1g-dev \
    pkg-config \
    ccache \
    mold \
    astyle \
    gettext \
    parallel \
    tmux \
    clangd

if [ "$(id -u)" -eq 0 ]; then
    python3 -m pip install --break-system-packages --no-cache-dir -q polib==1.2.0
else
    python3 -m pip install --user --break-system-packages --no-cache-dir -q polib==1.2.0
fi

if [ -f "$HOME/.bashrc" ]; then
    sed -i '/case \$- in/,/esac/d' "$HOME/.bashrc" 2>/dev/null || true
fi
touch "$HOME/.bashrc"
for line in \
    'export CCACHE_DIR="$HOME/.cache/ccache"' \
    'export CCACHE_MAXSIZE="4G"' \
    'export CCACHE_COMPRESS="1"' \
    'export CCACHE_SLOPPINESS="pch_defines,time_macros,include_file_ctime,include_file_mtime"' \
    'export LDFLAGS="-fuse-ld=mold"'
do
    grep -qxF "$line" "$HOME/.bashrc" || echo "$line" >> "$HOME/.bashrc"
done

mkdir -p "$HOME/.cache/ccache"
CCACHE_DIR="$HOME/.cache/ccache" ccache -M 4G >/dev/null

if [ -f Makefile ] && [ ! -x tools/format/json_formatter.cgi ]; then
    make -j"$(nproc)" tools/format/json_formatter.cgi RELEASE=1 >/dev/null
fi
