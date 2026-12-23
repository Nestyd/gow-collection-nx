#!/bin/bash
# Se ejecuta DENTRO de la imagen (lo lanza ../build.sh). Montajes: /repo (ro), /input (ro), /out, /profile (ro).
# Las claves y la licencia solo viven en /w/private, dentro del contenedor, que se borra al salir.
set -euo pipefail
D=/opt/gow
A=/repo/android-base
# Estas dos rutas son parte del perfil PGO publicado (GCC guarda un checksum de la ruta de cada fuente) y el
# GCOV_PREFIX_STRIP=3 del runtime cuenta con /w/<algo>/build. No cambiarlas sin grabar un perfil nuevo.
ROOT=/w/port-abc
RC=/w/recomp
P=/w/private
SD=/out/sd/switch/gow-nx
APP=$SD/game/PCSA00126
GAMES=${GAMES:-gow1}
PGO=${PGO:-repo}
RP=/w/recomp-perf       # vitarecomp con 0001-vitarecomp.patch: genera gow1, libc y libfios2 (gow2 sigue con el original)
PERF=$A/perf
ABC="-DARC_SWORD=1 -DARC_NEON_INTRIN=1 -DARC_LIVE_SYNC=1 -DARC_DLOCAL=1 -DARC_FAST_IMPORT=0 -DARC_FPCR_FZDN=0"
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

step "1/7 juego"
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

step "2/7 ELF"
export PYTHONPATH=$D/recomp/vitarecomp VITARECOMP_KEYS=$P/keys.json VITA_HEADERS_DB=$D/vita-headers/db \
       VITA3K_SRC=$D/vita3k PYTHONIOENCODING=utf-8 PYTHONDONTWRITEBYTECODE=1
recomp() { python3 -P -m vitarecomp "$@"; }
recomp_perf() { PYTHONPATH=$RP/vitarecomp python3 -P -m vitarecomp "$@"; }
mkdir -p "$RP"; cp -r "$D/recomp/vitarecomp" "$RP/"
( cd "$RP" && tr -d '\r' < "$PERF/0001-vitarecomp.patch" | git apply --whitespace=nowarn - )
[ -f "$RP/vitarecomp/vitarecomp/arm/passes.py" ] || { echo "error: no se aplicó 0001-vitarecomp.patch"; exit 1; }
recomp keys-import "$D/vita3k/vita3k/packages/src/sce_utils.cpp" -o "$P/keys.json" > /dev/null
decrypt() { # self elf
  recomp decrypt "$APP/$1" --rif "$P/work.bin" -o "$RC/elf/$2" > "$P/dec.log" 2>&1 \
    || { grep '^vitarecomp: error' "$P/dec.log" || true; echo "error descifrando $1"; exit 1; }
  echo "$1 -> $2"
}
for g in $GAMES; do decrypt $g.self $g.elf; done
# los shaders salen de los dos ejecutables, se compile gow2 o no
case " $GAMES " in *" gow2 "*) ;; *) if [ -f "$APP/gow2.self" ]; then decrypt gow2.self gow2.elf; fi ;; esac
for m in libc libfios2; do decrypt sce_module/$m.suprx $m.elf; done

step "3/7 ARM -> C"
cp "$A"/plans/*.json "$RC/"
cd "$RC"
GEN=$ROOT/gen
gen() { # recompilador plan módulo
  "$1" recomp --link out/$2/link.json --module $3 -o "$GEN/$3" > rc-$3.log 2>&1 || { tail -20 rc-$3.log; exit 1; }
  tail -1 rc-$3.log
}
first=1
for g in $GAMES; do
  mkdir -p out/$g
  recomp link $g-plan.json -o out/$g/link.json > link-$g.log 2>&1 || { tail -20 link-$g.log; exit 1; }
  if [ $first = 1 ]; then gen recomp_perf $g libc; gen recomp_perf $g libfios2; first=0; fi
  if [ $g = gow1 ]; then
    gen recomp_perf $g $g
    python3 -I "$PERF/patch_gow1_dt.py" "$GEN/gow1"
    python3 -I "$PERF/redirect.py" "$GEN/gow1"
    python3 -I "$PERF/bink_hook.py" "$GEN/gow1"
  else
    gen recomp $g $g
    python3 -P "$D/patches/patch_${g}_dt.py" "$GEN/$g"
    python3 -I "$PERF/bink_hook.py" "$GEN/$g"
  fi
done

step "4/7 fuentes del port"
S=$ROOT/build/src; UP=$ROOT/build/up
mkdir -p "$UP" "$S"/{vitart,arm,gow,nx}
git -c safe.directory='*' -C "$D/port" archive HEAD runtime/vitart runtime/arm games/gow | tar -x -C "$UP"
( cd "$UP" && git init -q . && tr -d '\r' < "$A/0001-runtime-merged-on-6cc45a6.patch" | git apply --whitespace=nowarn - \
  && tr -d '\r' < "$PERF/0002-runtime.patch" | git apply --whitespace=nowarn - )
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

step "5/7 módulos del juego (PGO: $PGO, LTO: ${LTO:-0})"
BASE=-O3; if [ "${LTO:-0}" = 1 ]; then BASE="$BASE -flto"; fi
PERF_MODS="libc libfios2"; OTHER_MODS=
for g in $GAMES; do if [ $g = gow1 ]; then PERF_MODS="$PERF_MODS gow1"; else OTHER_MODS="$OTHER_MODS $g"; fi; done
# PGOFLAGS/PGOLINK son del runtime; ARC_HOT_DEFAULT=219 lo deja todo encendido menos las cachés de Render (bit 4)
# y "nocomp" (bit 32); la lista de bits está en platform/nx/nx_platform.cpp
export PGOFLAGS=-DARC_HOT_DEFAULT=219 PGOLINK=
MOPT=$BASE; MPROF=; OOPT=$BASE
case $PGO in
  generate) # el perfil se graba con las funciones originales (las versiones a mano apagadas)
    MOPT="$BASE -fprofile-generate -fno-profile-values"; OOPT=$MOPT
    PGOFLAGS="-DGOW_PGO_GEN -DARC_HOT_DEFAULT=0"; PGOLINK=-fprofile-generate ;;
  repo|use)
    MPROF=/profile; [ $PGO = use ] || MPROF=$PERF/profile
    MOPT="-O3 -flto -fprofile-use -fno-profile-values -fprofile-partial-training -fprofile-correction -Wno-error=coverage-mismatch" ;;
esac
mods() { # opciones perfil módulos...
  local opt=$1 prof=$2; shift 2
  OPT="$opt" PROFILE="$prof" GEN=$GEN bash "$ROOT/scripts/compile_mods.sh" "$@"
}
nofit() {
  echo "error: el perfil PGO no encaja con este build: $1"
  echo "  Suele ser otra versión del juego, del recompilador o del compilador. Opciones: --no-pgo (más lento)"
  echo "  o grabar tu propio perfil con --pgo-generate / --pgo-use (ver README)."
  exit 1
}
if [ -n "$MPROF" ]; then # cada fuente generada tiene que tener su .gcda (arc_hot.c es nuevo y puede no tenerlo)
  for m in $PERF_MODS; do
    for c in "$GEN/$m"/*.c "$ROOT/build/src/arm/arc_runtime.c" "$ROOT/build/src/arm/arc_dll.c"; do
      b=$(basename "$c" .c)
      case $b in arc_hot|arc_image|arc_module|arc_table) continue ;; esac
      [ -f "$MPROF/$m/$b.gcda" ] || nofit "falta $m/$b.gcda"
    done
  done
fi
mods "$MOPT $ABC" "$MPROF" $PERF_MODS
if [ -n "$MPROF" ]; then
  bad=$(grep -hE -- "-W(coverage-mismatch|missing-profile|coverage-invalid)" $(for m in $PERF_MODS; do echo "$ROOT/build/modobj/$m/*.err"; done) \
        | grep -v "/arc_hot\.c:.*missing-profile" || true)
  if [ -n "$bad" ]; then echo "$bad" | head -10; nofit "$(echo "$bad" | wc -l) avisos de GCC"; fi
  echo "perfil PGO: encaja"
fi
if [ -n "$OTHER_MODS" ]; then # God of War II: sin las opciones de rendimiento; con perfil solo si es tuyo (--pgo-use)
  OPROF=
  for m in $OTHER_MODS; do
    if [ $PGO = use ] && ls /profile/$m/*.gcda > /dev/null 2>&1; then
      OPROF=/profile; OOPT="-O3 -flto -fprofile-use -fno-profile-values -fprofile-partial-training -fprofile-correction"
    fi
  done
  mods "$OOPT" "$OPROF" $OTHER_MODS
fi

step "6/7 enlazar"
for g in $GAMES; do
  GAME=$g VITART=$D/port VULKAN_INCLUDE=$D/vulkan NVK_STUB=$A/nvk_stub.c bash "$ROOT/scripts/build.sh" > "$P/link.log" 2>&1 \
    || { grep -E 'ERRO|error|undefined' "$P/link.log" | head -30; exit 1; }
  if [ $g = gow1 ]; then # las funciones a mano tienen que estar dentro del binario
    /opt/devkitpro/devkitA64/bin/aarch64-none-elf-nm "$ROOT/build/$g.elf" > "$P/nm.txt"
    for s in arc_hot_81118b58 arc_hot_8110e65c arc_hot_810b31ce arc_hot_810b354e arc_hot_flags; do
      grep -qw "$s" "$P/nm.txt" || { echo "error: $s no está en $g.elf"; exit 1; }
    done
  fi
  cp "$ROOT/build/$g.nro" "$SD/$g.nro"
  cp "$ROOT/build/$g.map" "/out/$g.map"
  cp "$ROOT/build/$g.elf" "/out/$g.elf"
done

step "7/7 shaders"
T0=$SECONDS
ELFS=()
for g in gow1 gow2; do if [ -f "$RC/elf/$g.elf" ]; then ELFS+=("$RC/elf/$g.elf"); fi; done
python3 -I "$A/scripts/extract_shaders.py" /w/gxp "${ELFS[@]}" --system "$APP/System.psarc"
tr -d '\r' < "$A/scripts/shaders.sh" | bash -s -- /w/gxp
echo "shaders: $((SECONDS - T0)) s"

step listo
ls -l "$SD"/*.nro
echo "Copia el contenido de out/sd/ a la raíz de la SD."
