# Compilar el fork desde un clon limpio

Un solo script (`build.sh`) que, dentro de Docker, parte de **tu copia del juego** y genera `gow1.nro`
(y `gow2.nro`). El port se compila sobre `runtime/` y `games/gow` del commit `6cc45a6` de
`luisxl15/GOD-OF-WAR-HD-COLLECTION-ANDROID-PORT` (el commit de vitaRT que usa `patches/` no está publicado),
sin NVK: **solo deko3d**.

Este repositorio no contiene código, datos, claves ni binarios del juego. **No compartas lo que salga de
`out/`**: el NRO lleva código recompilado del juego.

## Requisitos

- Docker (Docker Desktop en Windows y macOS; en Windows, ejecutar desde **Git Bash**). La imagen es x86-64.
- Unos 8 GB de memoria para Docker y unos 20 GB de disco libre.
- Internet la primera vez (se construye la imagen). La compilación en sí corre **sin red**.
- Tu copia de *God of War Collection* de PS Vita, **PCSA00126**, en `.zip` o en carpeta, con su licencia
  `sce_sys/package/work.bin` (o pásala con `--workbin`).

## Uso

```bash
git clone -b perf/switch-mejoras <url-de-este-fork> gow && cd gow/android-base
./build.sh --game "/ruta/God of War Collection (PCSA00126).zip"          # gow1.nro
./build.sh --game "/ruta/copia.zip" --gow2                               # gow1.nro y gow2.nro
```

Pasos: descifra la capa PFS, descifra los SELF, recompila ARM → C, aplica los parches de `dt` (FPS), monta
las fuentes del port, compila, enlaza y genera los shaders.

Salida en `android-base/out/`:

```
out/sd/switch/gow-nx/
├── gow1.nro  (gow2.nro)
├── shaders/             shaders.pak y shaders_dk.pak, sacados de tu copia
└── game/PCSA00126/      tu juego descifrado (la segunda vez se reutiliza)
```

Copia el contenido de `out/sd/` a la raíz de la SD. Abre el NRO desde el
Homebrew Menu en modo *title takeover* (mantén R al abrir un juego), no desde el Álbum. El launcher
`gow-nx.nro` no se compila aquí (`launcher/build.sh`).

Opciones: `--out DIR`, `--workbin ARCHIVO`, `--jobs N`, `--lto` (sin diferencia medida), `--no-pgo`,
`--pgo-generate`, `--pgo-use DIR`.

## Shaders: los genera el build

No hace falta jugar para obtenerlos. El renderizador lee `shaders/shaders.pak` y `shaders/shaders_dk.pak`, y el
build los saca de tu copia: los programas GXP están dentro de `gow1.self` y `gow2.self` (bloques gzip) y unos pocos en
`System.psarc`. Se extraen (`scripts/extract_shaders.py`), se traducen a SPIR-V y DKSH en paralelo y quedan en
`out/sd/switch/gow-nx/shaders/`, para los dos juegos aunque no pidas `--gow2`. Lo traducido se guarda en `out/cache/`:
las siguientes compilaciones no lo repiten. La primera vez este paso tardó unos 2 minutos con 16 hilos. El build avisa si el número de programas extraídos no es el esperado y
deja en `out/cache/shaders_sin_traducir.txt` los que el traductor no sabe convertir: con PCSA00126 son 2 de 10.060, que
tampoco están en el pack publicado del port. Contra ese pack, los 9.707 programas salen con SPIR-V idéntico (el
traductor lleva un arreglo, `perf/0003-usse-gather.patch`). En el pack de deko3d algunos DKSH cambian en un byte entre
compilaciones porque `uam` no es determinista.

Rescate, solo si el log del juego dice `sem spv no cache`: copia `sdmc:/switch/gow-nx/shaders/miss/` al PC y

```bash
./build.sh shaders /ruta/miss
```

Añade esos programas a los dos `.pak`. **Los `.gxp`, SPIR-V, DKSH y `.pak` salen del juego: no los compartas.**

## Rendimiento: qué se aplica solo

Por defecto `build.sh` genera God of War con todas las mejoras medidas (detalle en [PERFORMANCE.md](PERFORMANCE.md)):

- recompilador con `perf/0001-vitarecomp.patch` y banderas `ARC_SWORD`, `ARC_NEON_INTRIN`, `ARC_LIVE_SYNC`,
  `ARC_DLOCAL` (`ARC_FAST_IMPORT` y `ARC_FPCR_FZDN` quedan apagadas);
- cuatro funciones reescritas a mano (`perf/arc_hot.c`), encendidas; `perf/redirect.py` las conecta;
- cambios del runtime (`perf/0002-runtime.patch`): vídeo HD, límite de 60, texturas bajas, cola de copia y audio rápido; en
  `platform/nx`,
  `Particle Thread` en el núcleo 2 con prioridad `0x2A`;
- `perf/bink_hook.py`: el vídeo HD sigue al reproductor del juego desde el primer fotograma (en los dos juegos);
- el perfil PGO de `perf/profile/` (solo contadores de ejecución, sin código ni datos del juego).

Sin `data/vitart_options.ini` (primera vez), el juego arranca con **VSync activado y Frame rate Máximo**; si ya existe,
no se toca.

El build **termina con error** si un parche no se aplica o si las funciones a mano o el perfil no encajan (otra versión
del juego, del recompilador o del compilador). Con `--no-pgo` se compila sin perfil, más lento. God of War II se
compila con el recompilador original y sin perfil (libc y libfios2 sí llevan las mejoras).

En vivo, por la telemetría: `opt part=0|1` (partículas), `opt neon=0|1` (matrices y vértices), `opt cola=0|1` (cola de
copia), `opt audio=0|1`, todas encendidas; `opt render=0|1` (cachés de `Render`, apagadas: sin mejora demostrada) y
`opt todo=0|1` (partículas, NEON, cola y audio). También `opt cine=0|1` (vídeo HD exacto) y `opt ritmo=0|1` (límite de 60 que
recupera retrasos), encendidas, y `opt nocomp=0|1` (quita el compresor de sonido que añade el port), apagada.

ZL + R3 pone una marca. Cada marca, y cada bajón por debajo de 58,5 FPS, guarda una captura en `logs/captura_*.jpg` y la envía al
PC (carpeta `capturas` junto al registro). Solo para diagnóstico: `gpu aa=0 up=0 sharp=0 aniso=1 tile=64` cambia ajustes gráficos
sin guardarlos, `draws` registra los dibujos de un fotograma y guarda sus texturas en la SD (son del juego: no las compartas) y
`hide 10 14` oculta esos dibujos (`hide` los devuelve). Sin `data/telemetry.txt` nada de esto funciona ni escribe en la SD, salvo
la captura de una marca.

Pruebas de PC de la cola y del audio (con la imagen ya construida, desde la raíz del repositorio):

```bash
MSYS_NO_PATHCONV=1 docker run --rm --network none -v "$(pwd -W 2>/dev/null || pwd):/repo:ro" gow-nx-build:1 bash -c "tr -d '\r' < /repo/android-base/perf/tests/run.sh | bash"
```

## PGO con tu propio perfil (opcional)

1. `./build.sh --game ... --pgo-generate` y copia ese NRO a la SD. En la SD, crea antes las carpetas
   `switch/gow-nx/pgo/obj_gow1` y `switch/gow-nx/pgo/modobj/{gow1,libc,libfios2}` (libgcov no las crea).
2. En el PC: `python -I ../tools/telemetry/telemetry_listener.py`; en la SD, `data/telemetry.txt` con
   `IP_DEL_PC:28771`.
3. Juega las zonas pesadas y añade la línea `gcov` al `cmd.txt` que está junto al receptor.
4. Copia `sdmc:/switch/gow-nx/pgo/modobj` al PC (contiene `gow1/`, `libc/`, `libfios2/` con los `.gcda`).
5. `./build.sh --game ... --pgo-use /ruta/modobj`

Un perfil solo sirve para el mismo C generado, las mismas rutas dentro del contenedor y el mismo compilador (todo
fijado aquí).

## Vídeos HD (opcional)

Si tienes un pack de cinemáticas HD en `.bk2` (carpetas `gow1/` y `gow2/`), se convierten a H.264 720p30, que
la Switch decodifica por hardware:

```bash
./build.sh videos "/ruta/al/pack/_movies/PSP2"
```

Salida en `out/sd/switch/gow-nx/data/videos/`, con su `index.tsv`.

## Qué se descarga

Versiones fijadas en [versions.env](versions.env) y en el [Dockerfile](Dockerfile) (imagen oficial
`devkitpro/devkita64` por digest): el port de PC/Android de luisxl15, `vitarecomp`, `vita-headers`,
`sce_utils.cpp` de Vita3K (de ahí se genera `keys.json` en cada compilación, dentro del contenedor),
`Vita3K/psvpfstools`, Vulkan-Headers y volk. Los paquetes `apt` de Debian no van fijados.

Cada proyecto conserva su licencia; ver [../THIRD_PARTY_NOTICES.md](../THIRD_PARTY_NOTICES.md).

## Qué hay en esta carpeta

| Archivo | Para qué |
|---|---|
| `build.sh` | punto de entrada (en el PC) |
| `scripts/container_build.sh` | los pasos, dentro del contenedor |
| `scripts/extract_shaders.py`, `scripts/shaders.sh` | sacan los shaders de tu copia y los traducen |
| `0001-runtime-merged-on-6cc45a6.patch`, `MERGE_NOTES.md` | cambios del port sobre la base y cómo se fusionaron |
| `perf/` | parches de rendimiento, funciones a mano y perfil PGO |
| `plans/` | planos de enlace (dirección base de cada módulo) |
| `pfsdec/` | descifrado PFS con tu `work.bin` |
| `nvk_stub.c` | sustituye a NVK |

## Resultados (God of War, portátil, CPU 1020 MHz, combate contra la Hydra)

Una consola y pocas partidas. Con VSync desactivado, de 34,8 FPS de media en la primera medición a 62,7 con todo
encendido; con VSync activado + Máximo, 59,2 FPS y ~1,3 % de refrescos repetidos. No son 60 estables. Detalle, lo que
no sirvió y lo pendiente en [PERFORMANCE.md](PERFORMANCE.md).

## Telemetría

`data/telemetry.txt` con `ip:puerto` del PC activa el envío; `tools/telemetry/telemetry_listener.py` la recibe y admite
órdenes en vivo (reparto de hilos, `opt`). Con `sd` en lugar de `ip:puerto` no usa la red: registra en
`logs/viaje_NNN.ndjson`. Sin ese archivo no se conecta ni escribe nada.
