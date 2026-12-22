#!/bin/bash
# (dentro de la imagen) .gxp -> SPIR-V -> shaders.pak + shaders_dk.pak en out/sd/switch/gow-nx/shaders/
# Lo usa el build (con los .gxp extraídos de tus ejecutables) y "build.sh shaders <carpeta>" (rescate, con shaders/miss).
# Caché en out/cache: solo se traduce lo que falta, y los .pak salen de todo lo que haya en ella.
set -euo pipefail
set -a; . <(tr -d '\r' < /opt/gow-setup/versions.env); set +a
# otro traductor u otro parche, otra caché
PATCH=/repo/android-base/perf/0003-usse-gather.patch
SPV=/out/cache/spv-${RECOMP_SHA:0:12}-$(tr -d '\r' < "$PATCH" | sha256sum | head -c 8)
DST=/out/sd/switch/gow-nx/shaders
N=${JOBS:-$(nproc)}
mkdir -p "$SPV" "$DST"
export PYTHONDONTWRITEBYTECODE=1
# copia del traductor con el arreglo de gather4 (sin él, 2 programas del juego no se traducen)
T=$(mktemp -d)
cp -r /opt/gow/recomp/tools /opt/gow/recomp/vitarecomp "$T/"
( cd "$T" && tr -d '\r' < "$PATCH" | git apply --whitespace=nowarn - )
W=$(mktemp -d)
i=0
for f in "$1"/*.gxp; do
  [ -f "$f" ] || { echo "error: no hay .gxp en la carpeta"; exit 1; }
  d=$W/$((i % N)); [ $i -ge "$N" ] || mkdir "$d"
  ln -s "$(readlink -f "$f")" "$d/"
  i=$((i + 1))
done
echo "traduciendo $i programas a SPIR-V ($N procesos)..."
pids=()
for d in "$W"/*/; do
  PYTHONPATH="$T/vitarecomp" python3 -P "$T/tools/usse_build_cache.py" "$SPV" "${d%/}" > "${d%/}.log" 2>&1 &
  pids+=($!)
done
for p in "${pids[@]}"; do
  wait "$p" || { tail -5 "$W"/*.log; echo "error: falló la traducción de shaders"; exit 1; }
done
awk '/ programas: /{t+=$1; n+=$3; for (i=1;i<=NF;i++) { if ($i=="já") c+=$(i-1); if ($i=="sem") f+=$(i-1) }}
     END{printf "SPIR-V: %d programas, %d nuevos, %d ya en caché, %d sin traducción\n", t, n, c, f}' "$W"/*.log
grep -h "^  [0-9a-f]\{16\}: " "$W"/*.log > /out/cache/shaders_sin_traducir.txt || true
if [ -s /out/cache/shaders_sin_traducir.txt ]; then
  echo "sin traducción (lista completa en out/cache/shaders_sin_traducir.txt):"; head -10 /out/cache/shaders_sin_traducir.txt
fi
rm -rf "$W" "$T"
python3 -P /repo/tools/pack_shaders.py "$SPV" "$DST/shaders.pak"
# pack_shaders_dk deja su caché de .dksh junto a la salida: se genera en out/cache y solo se copia el pack
SPIRV_CROSS=$(command -v spirv-cross) UAM=/opt/devkitpro/tools/bin/uam \
  python3 -P /repo/tools/pack_shaders_dk.py "$DST/shaders.pak" /out/cache/shaders_dk.pak "$N"
cp /out/cache/shaders_dk.pak "$DST/shaders_dk.pak"
ls -l "$DST"
