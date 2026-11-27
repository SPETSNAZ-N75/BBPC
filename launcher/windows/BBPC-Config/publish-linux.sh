#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
launcher=${BBPC_LAUNCHER_SRC:-${LANTERN_LAUNCHER_SRC:-$(cd -- "$(dirname -- "$0")/.." && pwd)}}
out=${1:?usage: publish-linux.sh <output folder> [version] [informational version]}
version=${2:-0.9.9}
informational=${3:-$version}
tree=${BBPC_CONFIG_TREE:-${LANTERN_LAUNCHER_TREE:-$HOME/bbpc-config-build}}
mkdir -p "$tree"
rsync -a --delete --exclude bin --exclude obj --exclude '*.user' \
    "$launcher/BloodborneLauncher" "$launcher/BBPC-Config" "$launcher/Shared" "$tree/"
find "$tree" -type f \( -name '*.cs' -o -name '*.csproj' -o -name '*.axaml' -o -name '*.json' -o -name '*.manifest' \) \
    -exec sed -i 's/\r$//' {} +
rm -rf "$out"
dotnet publish "$tree/BBPC-Config/BBPC-Config.csproj" -c Release -r linux-x64 \
    -p:Version="$version" -p:InformationalVersion="$informational" -o "$out" --nologo
rm -f "$out"/*.dbg "$out"/*.pdb
chmod 755 "$out/BBPC-Config"
