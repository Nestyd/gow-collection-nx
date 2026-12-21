#!/bin/bash
# (dentro de la imagen) .gxp capturados por el juego (shaders/miss de la SD) -> shaders.pak + shaders_dk.pak
# Uso: build.sh shaders <carpeta>. El caché queda en out/cache: cada ronda solo traduce lo nuevo.
set -euo pipefail
SPV=/out/cache/spv
DST=/out/sd/switch/gow-nx/shaders
mkdir -p "$SPV" "$DST"
export PYTHONDONTWRITEBYTECODE=1
python3 -P /opt/gow/recomp/tools/usse_build_cache.py "$SPV" "$1"
python3 -P /repo/tools/pack_shaders.py "$SPV" "$DST/shaders.pak"
# pack_shaders_dk deja su caché de .dksh junto a la salida: se genera en out/cache y solo se copia el pack
SPIRV_CROSS=$(command -v spirv-cross) UAM=/opt/devkitpro/tools/bin/uam \
  python3 -P /repo/tools/pack_shaders_dk.py "$DST/shaders.pak" /out/cache/shaders_dk.pak
cp /out/cache/shaders_dk.pak "$DST/shaders_dk.pak"
ls -l "$DST"
