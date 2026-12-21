#!/bin/bash
# Se ejecuta DENTRO de la imagen (lo lanza ../build.sh). Montajes: /repo (ro), /input (ro), /out, /profile (ro).
# Las claves y la licencia solo viven en /w/private, dentro del contenedor, que se borra al salir.
set -euo pipefail
D=/opt/gow
A=/repo/android-base
ROOT=/w/port            # GCOV_PREFIX_STRIP=3 del runtime cuenta con /w/port/build
RC=/w/recomp
P=/w/private
SD=/out/sd/switch/gow-nx
APP=$SD/game/PCSA00126
GAMES=${GAMES:-gow1}
PGO=${PGO:-none}
export JOBS=${JOBS:-$(nproc)}
umask 022
mkdir -p "$ROOT/scripts" "$RC/elf" "$P" "$SD"
chmod 700 "$P"
finish() {
  rm -f /w/private/work.bin /w/private/keys.json /w/private/pfs.log /w/private/dec.log
  if [ -n "${HOST_OWNER:-}" ]; then chown -R "$HOST_OWNER" /out || true; fi
}
trap finish EXIT
step() { echo; echo "=== $* ($(date +%H:%M:%S))"; }

step "1/6 juego"
SRC=
if [ ! -f "$APP/.descifrado" ] || [ ! -f /input/work.bin ]; then
  if [ -e /input/game ]; then SRC=$(python3 -I "$A/scripts/unpack_game.py" /input/game /w/enc); fi
fi
if [ -f /input/work.bin ]; then cp /input/work.bin "$P/work.bin"
elif [ -n "$SRC" ] && [ -f "$SRC/sce_sys/package/work.bin" ]; then cp "$SRC/sce_sys/package/work.bin" "$P/work.bin"
else echo "error: falta work.bin (pasa --game con la copia que lo contiene, o --workbin)"; exit 1; fi

if [ -f "$APP/.descifrado" ]; then
  echo "ya descifrado en la salida: se reutiliza"
else
  [ -n "$SRC" ] || { echo "error: falta --game"; exit 1; }
  mkdir -p "$APP"
  if [ -f "$SRC/sce_pfs/files.db" ]; then
    echo "descifrando PFS (varios minutos)..."
    # la herramienta imprime la licencia: su salida no se muestra ni se conserva
    pfsdec "$P/work.bin" "$SRC" "$APP" > "$P/pfs.log" 2>&1 || { echo "error: falló el descifrado PFS (¿work.bin de esta copia?)"; exit 1; }
    rm -f /w/private/pfs.log
  else
    echo "la copia ya viene sin capa PFS: se copia"
    cp -r "$SRC/." "$APP/"
  fi
  # la licencia no hace falta en la SD
  rm -f /out/sd/switch/gow-nx/game/PCSA00126/sce_sys/package/work.bin
  for f in gow1.self gow2.self sce_module/libc.suprx sce_module/libfios2.suprx; do
    [ "$(head -c 3 "$APP/$f" 2>/dev/null)" = SCE ] || { echo "error: $f no quedó descifrado"; exit 1; }
  done
  touch "$APP/.descifrado"
fi

step "2/6 ELF"
export PYTHONPATH=$D/recomp/vitarecomp VITARECOMP_KEYS=$P/keys.json VITA_HEADERS_DB=$D/vita-headers/db \
       VITA3K_SRC=$D/vita3k PYTHONIOENCODING=utf-8 PYTHONDONTWRITEBYTECODE=1
recomp() { python3 -P -m vitarecomp "$@"; }
recomp keys-import "$D/vita3k/vita3k/packages/src/sce_utils.cpp" -o "$P/keys.json" > /dev/null
decrypt() { # self elf
  recomp decrypt "$APP/$1" --rif "$P/work.bin" -o "$RC/elf/$2" > "$P/dec.log" 2>&1 \
    || { grep '^vitarecomp: error' "$P/dec.log" || true; echo "error descifrando $1"; exit 1; }
  echo "$1 -> $2"
}
for g in $GAMES; do decrypt $g.self $g.elf; done
for m in libc libfios2; do decrypt sce_module/$m.suprx $m.elf; done

step "3/6 ARM -> C"
cp "$A"/plans/*.json "$RC/"
cd "$RC"
gen() { # plan módulo
  recomp recomp --link out/$1/link.json --module $2 -o out/gen/$2 > rc-$2.log 2>&1 || { tail -20 rc-$2.log; exit 1; }
  tail -1 rc-$2.log
}
first=1
for g in $GAMES; do
  mkdir -p out/$g
  recomp link $g-plan.json -o out/$g/link.json > link-$g.log 2>&1 || { tail -20 link-$g.log; exit 1; }
  if [ $first = 1 ]; then gen $g libc; gen $g libfios2; first=0; fi
  gen $g $g
  python3 -P "$D/patches/patch_${g}_dt.py" out/gen/$g
done

step "4/6 fuentes del port"
S=$ROOT/build/src; UP=$ROOT/build/up
mkdir -p "$UP" "$S"/{vitart,arm,gow,nx}
git -c safe.directory='*' -C "$D/port" archive HEAD runtime/vitart runtime/arm games/gow | tar -x -C "$UP"
( cd "$UP" && git init -q . && tr -d '\r' < "$A/0001-runtime-merged-on-6cc45a6.patch" | git apply --whitespace=nowarn - )
for f in "$UP"/runtime/vitart/*; do
  case $(basename "$f") in   # solo PC
    gxm_d3d11.cpp|gxm_window.cpp|host_audio.cpp|host_input.cpp|trophy_banner.cpp|video_hd.cpp) ;;
    *) cp -r "$f" "$S/vitart/" ;;
  esac
done
cp "$UP"/runtime/arm/* "$S/arm/"
cp "$UP"/games/gow/*.cpp "$S/gow/"
cp -r /repo/platform/nx/. "$S/nx/"
for f in build.sh compile_mods.sh; do tr -d '\r' < "$A/scripts/$f" > "$ROOT/scripts/$f"; done

step "5/6 módulos del juego (PGO: $PGO, LTO: ${LTO:-0})"
OPT=-O3; if [ "${LTO:-0}" = 1 ]; then OPT="$OPT -flto"; fi
export PGOFLAGS= PGOLINK= PROFILE=
case $PGO in
  generate) OPT="$OPT -fprofile-generate -fno-profile-values"; PGOFLAGS=-DGOW_PGO_GEN; PGOLINK=-fprofile-generate ;;
  use)      OPT="$OPT -fprofile-use -fno-profile-values -fprofile-partial-training -fprofile-correction"
            PROFILE=/profile
            for m in libc libfios2 $GAMES; do
              ls /profile/$m/*.gcda > /dev/null 2>&1 || { echo "error: falta el perfil $m/*.gcda en --pgo-use"; exit 1; }
            done ;;
esac
export OPT
GEN=$RC/out/gen bash "$ROOT/scripts/compile_mods.sh" libc libfios2 $GAMES

step "6/6 enlazar"
for g in $GAMES; do
  GAME=$g VITART=$D/port VULKAN_INCLUDE=$D/vulkan NVK_STUB=$A/nvk_stub.c bash "$ROOT/scripts/build.sh" > "$P/link.log" 2>&1 \
    || { grep -E 'ERRO|error|undefined' "$P/link.log" | head -30; exit 1; }
  cp "$ROOT/build/$g.nro" "$SD/$g.nro"
  cp "$ROOT/build/$g.map" "/out/$g.map"
done

step listo
ls -l "$SD"/*.nro
echo "Copia el contenido de out/sd/ a la raíz de la SD (ver README: faltan shaders/)."
