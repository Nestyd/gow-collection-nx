#!/bin/bash
# Build del fork desde un clon limpio, dentro de Docker. Uso: ./build.sh --help
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
IMAGE=${GOW_IMAGE:-gow-nx-build:1}
usage() {
  cat <<'U'
uso:
  build.sh --game <copia.zip|carpeta> [opciones]     compila gow1.nro (y gow2.nro con --gow2)
  build.sh videos <carpeta con .bk2 HD> [--out DIR]  convierte los vídeos HD a mp4 (opcional)
  build.sh shaders <carpeta con .gxp> [--out DIR]    rescate: añade a los .pak los de shaders/miss (el build ya los genera)

opciones:
  --out DIR          salida (por defecto android-base/out)
  --workbin ARCHIVO  licencia, si no está en sce_sys/package/work.bin de la copia
  --gow2             compila también God of War II
  --pgo-generate     build instrumentado para grabar tu perfil
  --pgo-use DIR      optimiza con tu perfil (DIR/{gow1,libc,libfios2}/*.gcda) en lugar del de perf/profile
  --no-pgo           compila sin perfil (por defecto se usa perf/profile)
  --lto              añade -flto a los módulos (con perfil ya va puesto)
  --jobs N           compilaciones en paralelo
U
}
host() { # ruta absoluta en la forma que entiende docker
  local d f=
  if [ -d "$1" ]; then d=$1; else d=$(dirname "$1"); f=/$(basename "$1"); fi
  d=$(cd "$d" && { pwd -W 2>/dev/null || pwd; })
  printf '%s%s' "$d" "$f"
}

CMD=build SRC=
case ${1:-} in videos|shaders) CMD=$1; shift; SRC=${1:?falta la carpeta}; shift ;; esac
GAME= OUT=$HERE/out WORKBIN= GAMES=gow1 PGO=repo PROF= LTO=0 JOBS=
while [ $# -gt 0 ]; do
  case $1 in
    --game) GAME=${2:?}; shift 2 ;;
    --out) OUT=${2:?}; shift 2 ;;
    --workbin) WORKBIN=${2:?}; shift 2 ;;
    --gow2) GAMES="gow1 gow2"; shift ;;
    --pgo-generate) PGO=generate; shift ;;
    --pgo-use) PGO=use; PROF=${2:?}; shift 2 ;;
    --lto) LTO=1; shift ;;
    --no-pgo) PGO=none; shift ;;
    --jobs) JOBS=${2:?}; shift 2 ;;
    -h|--help) usage; exit 0 ;;
    *) echo "opción desconocida: $1"; usage; exit 2 ;;
  esac
done

command -v docker > /dev/null || { echo "falta Docker"; exit 1; }
if [ "$CMD" = build ] && [ -z "$GAME" ] && [ -z "$WORKBIN" ]; then usage; exit 2; fi
for f in "$SRC" "$GAME" "$WORKBIN" "$PROF"; do [ -z "$f" ] || [ -e "$f" ] || { echo "no existe: $f"; exit 1; }; done
mkdir -p "$OUT"
REPO=$(host "$HERE/..")
RUN=(docker run --rm --network none -v "$REPO:/repo:ro" -v "$(host "$OUT"):/out")
case $(uname -s) in Linux) RUN+=(-e "HOST_OWNER=$(id -u):$(id -g)") ;; esac
CTX=$(host "$HERE")
[ -z "$SRC" ] || RUN+=(-v "$(host "$SRC"):/input/src:ro")
[ -z "$GAME" ] || RUN+=(-v "$(host "$GAME"):/input/game:ro")
[ -z "$WORKBIN" ] || RUN+=(-v "$(host "$WORKBIN"):/input/work.bin:ro")
[ -z "$PROF" ] || RUN+=(-v "$(host "$PROF"):/profile:ro")
export MSYS_NO_PATHCONV=1 MSYS2_ARG_CONV_EXCL='*'   # que Git Bash no reescriba las rutas del contenedor
docker build -t "$IMAGE" "$CTX"

case $CMD in
  videos)
    "${RUN[@]}" "$IMAGE" python3 -I /repo/android-base/scripts/convert_videos.py /input/src /out/sd/switch/gow-nx/data/videos ;;
  shaders)
    "${RUN[@]}" "$IMAGE" bash -c "tr -d '\r' < /repo/android-base/scripts/shaders.sh | bash -s -- /input/src" ;;
  build)
    "${RUN[@]}" -e "GAMES=$GAMES" -e "PGO=$PGO" -e "LTO=$LTO" ${JOBS:+-e "JOBS=$JOBS"} "$IMAGE" bash -c \
      "tr -d '\r' < /repo/android-base/scripts/container_build.sh | bash" ;;
esac
