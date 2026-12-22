#!/bin/bash
# Pruebas de PC de "opt cola" y "opt audio", dentro de la imagen del build (ya construida por build.sh).
# Desde la raiz del repositorio, en Git Bash o Linux:
#   MSYS_NO_PATHCONV=1 docker run --rm --network none -v "$(pwd -W 2>/dev/null || pwd):/repo:ro" gow-nx-build:1 bash -c "tr -d '\r' < /repo/android-base/perf/tests/run.sh | bash"
# El audio se compara bit a bit; las fuentes del runtime se montan con los mismos parches que usa el build.
# Ojo: es x86 sin FMA. En la Switch gcc puede fundir multiplicacion y suma (-ffp-contract=fast en gnu++) y el reverb
# rapido difiere del original en el ultimo bit (medido en PC con -march=haswell -ffp-contract=fast: maximo 3,6e-07).
set -euo pipefail
A=/repo/android-base
W=$(mktemp -d); mkdir "$W/up"; cd "$W/up"
git -c safe.directory='*' -C /opt/gow/port archive HEAD runtime/vitart runtime/arm games/gow | tar -x -C "$W/up"
git init -q .
tr -d '\r' < "$A/0001-runtime-merged-on-6cc45a6.patch" | git apply --whitespace=nowarn -
tr -d '\r' < "$A/perf/0002-runtime.patch" | git apply --whitespace=nowarn -

echo "== cola de copia (3 modos, 12 s cada uno)"
g++ -O2 -std=c++17 -pthread "$A/perf/tests/cola.cpp" -o "$W/cola"
for modo in 0 1 2; do "$W/cola" $modo; done

echo "== audio: original frente a rapido"
python3 -I "$A/perf/tests/audio/gen.py" runtime/vitart/hle_ngs.cpp "$W/audio.cpp"
g++ -O3 -std=c++17 "$W/audio.cpp" -o "$W/audio"
"$W/audio"
