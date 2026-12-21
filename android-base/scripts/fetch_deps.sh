#!/bin/bash
# (docker build) Clona las dependencias en los commits de versions.env y compila pfsdec.
set -euo pipefail
SETUP=$1; D=$2
set -a; . <(tr -d '\r' < "$SETUP/versions.env"); set +a
export GIT_CONFIG_COUNT=2 GIT_CONFIG_KEY_0=core.autocrlf GIT_CONFIG_VALUE_0=false \
       GIT_CONFIG_KEY_1=advice.detachedHead GIT_CONFIG_VALUE_1=false
mkdir -p "$D"

fetch() { # dir url sha [formato]
  git init -q ${4:+--object-format=$4} "$D/$1"
  git -C "$D/$1" remote add origin "$2"
  git -C "$D/$1" fetch -q --depth 1 origin "$3"
  git -C "$D/$1" checkout -q FETCH_HEAD
  [ "$(git -C "$D/$1" rev-parse HEAD)" = "$3" ] || { echo "SHA inesperado en $1"; exit 1; }
  echo "== $1 $3"
}
fetch port         "$PORT_REPO"           "$PORT_SHA"
fetch recomp       "$RECOMP_REPO"         "$RECOMP_SHA" sha256
fetch vita-headers "$VITA_HEADERS_REPO"   "$VITA_HEADERS_SHA"
fetch vk-headers   "$VULKAN_HEADERS_REPO" "$VULKAN_HEADERS_SHA"
fetch volk         "$VOLK_REPO"           "$VOLK_SHA"
fetch psvpfstools  "$PSVPFSTOOLS_REPO"    "$PSVPFSTOOLS_SHA"
git -C "$D/psvpfstools" submodule update -q --init --recursive

# Cabeceras de Vulkan + Volk/ en la forma que espera build.sh
mkdir -p "$D/vulkan/Volk"
cp -r "$D/vk-headers/include/vulkan" "$D/vk-headers/include/vk_video" "$D/vulkan/"
cp "$D/volk/volk.c" "$D/volk/volk.h" "$D/vulkan/Volk/"

mkdir -p "$D/vita3k/vita3k/packages/src" "$D/patches"
S="$D/vita3k/vita3k/packages/src/sce_utils.cpp"
curl -fsSL "$SCE_UTILS_URL" -o "$S"
echo "$SCE_UTILS_SHA256  $S" | sha256sum -c --quiet
for p in patch_gow1_dt.py patch_gow2_dt.py; do curl -fsSL "$PATCHES_RAW/$p" -o "$D/patches/$p"; done

cmake -S "$SETUP/pfsdec" -B /tmp/pfsdec -DCMAKE_BUILD_TYPE=Release -DPSVPFSTOOLS="$D/psvpfstools" > /tmp/pfsdec.cmake.log
cmake --build /tmp/pfsdec --target pfsdec -j"$(nproc)" > /tmp/pfsdec.build.log 2>&1 || { tail -30 /tmp/pfsdec.build.log; exit 1; }
install -m755 /tmp/pfsdec/pfsdec /usr/local/bin/pfsdec
