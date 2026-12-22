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
las fuentes del port, compila y enlaza.

Salida en `android-base/out/`:

```
out/sd/switch/gow-nx/
├── gow1.nro  (gow2.nro)
└── game/PCSA00126/      tu juego descifrado (la segunda vez se reutiliza)
```

Copia el contenido de `out/sd/` a la raíz de la SD y añade `shaders/` (ver abajo). Abre el NRO desde el
Homebrew Menu en modo *title takeover* (mantén R al abrir un juego), no desde el Álbum. El launcher
`gow-nx.nro` no se compila aquí (`launcher/build.sh`).

Opciones: `--out DIR`, `--workbin ARCHIVO`, `--jobs N`, `--lto` (sin diferencia medida), `--no-pgo`,
`--pgo-generate`, `--pgo-use DIR`.

## Shaders (imprescindibles para ver imagen)

El renderizador lee `shaders/shaders.pak` y `shaders/shaders_dk.pak`, que salen de los programas GXP **del
juego**. Cuando falta uno, el juego lo guarda en `sdmc:/switch/gow-nx/shaders/miss/`. Copia esa carpeta al PC y:

```bash
./build.sh shaders /ruta/miss
```

Deja los dos `.pak` en `out/sd/switch/gow-nx/shaders/` (lo ya traducido queda en `out/cache/`). Cópialos a la
SD, borra `shaders/miss` y repite hasta que el log no diga `sem spv no cache`. Con un pack incompleto
*God of War II* se queda en la primera carga. Más detalle (en portugués): [../docs/BUILDING.md](../docs/BUILDING.md).

## Rendimiento: qué se aplica solo

Por defecto `build.sh` genera God of War con todas las mejoras medidas (detalle en [PERFORMANCE.md](PERFORMANCE.md)):

- recompilador con `perf/0001-vitarecomp.patch` y banderas `ARC_SWORD`, `ARC_NEON_INTRIN`, `ARC_LIVE_SYNC`,
  `ARC_DLOCAL` (`ARC_FAST_IMPORT` y `ARC_FPCR_FZDN` quedan apagadas);
- cuatro funciones reescritas a mano (`perf/arc_hot.c`), encendidas; `perf/redirect.py` las conecta;
- el perfil PGO de `perf/profile/` (solo contadores de ejecución, sin código ni datos del juego).

El build **termina con error** si el parche, las funciones a mano o el perfil no encajan (otra versión del juego,
del recompilador o del compilador). Con `--no-pgo` se compila sin perfil, más lento. God of War II se compila con
el recompilador original y sin perfil (libc y libfios2 sí llevan las mejoras).

En vivo, por la telemetría: `opt part=0|1` (partículas), `opt neon=0|1` (matrices y vértices),
`opt render=0|1` (cachés de `Render`, apagadas: sin probar en consola) y `opt todo=0|1`. ZL + R3 pone una marca.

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
| `0001-runtime-merged-on-6cc45a6.patch`, `MERGE_NOTES.md` | cambios del port sobre la base y cómo se fusionaron |
| `perf/` | parches de rendimiento, funciones a mano y perfil PGO |
| `plans/` | planos de enlace (dirección base de cada módulo) |
| `pfsdec/` | descifrado PFS con tu `work.bin` |
| `nvk_stub.c` | sustituye a NVK |

## Cambios de rendimiento y resultados (God of War, portátil, CPU 1020 MHz, combate contra la Hydra)

| Cambio | Efecto medido (pocas partidas, orientativo) |
|---|---|
| `Particle Thread` con prioridad 0x2A (`data/tuning.txt`) | +6 % FPS; segundos bajo 30 FPS de 15 % a 4 % |
| PGO de los módulos recompilados | segundos bajo 30 FPS de 4 % a 0 % |
| Precarga de `shaders.pak` en RAM | parada de ~9 s al arrancar eliminada |
| Sin el diagnóstico periódico de imagen (gravaba un PPM en el cuadro 900) | parada de ~6 s eliminada |
| LTO | sin diferencia apreciable |
| Hilo `copia dk` en el 4.º núcleo (forwarder de 4 núcleos) | sin diferencia |

No se alcanzan 60 FPS estables: en combate quedan ~42-45 FPS y ~20 ms de trabajo de `main` por cuadro.

## Telemetría

`data/telemetry.txt` con `ip:puerto` del PC activa el envío; `tools/telemetry/telemetry_listener.py` la recibe
y admite órdenes en vivo (reparto de hilos). Sin ese archivo no se conecta a nada.
