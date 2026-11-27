#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
launcher=${BBPC_LAUNCHER_SRC:-${LANTERN_LAUNCHER_SRC:-$(cd -- "$(dirname -- "$0")/.." && pwd)}}
out=${1:?usage: publish-linux.sh <output folder> [version] [informational version]}
version=${2:-1.0.0}
informational=${3:-$version}
tree=${BBPC_CONFIG_TREE:-${LANTERN_LAUNCHER_TREE:-$HOME/bbpc-config-build}}
mkdir -p "$tree"
rsync -a --delete --exclude bin --exclude obj --exclude '*.user' \
    "$launcher/Core" "$launcher/GlobalUsings.cs" "$launcher/Localization" \
    "$launcher/BBPC-Config" "$launcher/BBPC" "$launcher/Shared" "$tree/"
find "$tree" -type f \( -name '*.cs' -o -name '*.csproj' -o -name '*.axaml' -o -name '*.json' -o -name '*.manifest' \) \
    -exec sed -i 's/\r$//' {} +
rm -rf "$out"
# Both binaries in one folder: BBPC-Config (the configuration tool) and BBPC (a start with
# the settings it saved, no window).
dotnet publish "$tree/BBPC-Config/BBPC-Config.csproj" -c Release -r linux-x64 \
    -p:Version="$version" -p:InformationalVersion="$informational" -o "$out" --nologo
dotnet publish "$tree/BBPC/BBPC.csproj" -c Release -r linux-x64 \
    -p:Version="$version" -p:InformationalVersion="$informational" -o "$out" --nologo
rm -f "$out"/*.dbg "$out"/*.pdb
chmod 755 "$out/BBPC-Config" "$out/BBPC"
