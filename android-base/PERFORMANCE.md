# Rendimiento: lo investigado, lo medido y lo que falta

Para no repetir investigaciones. God of War (Vita), Switch portátil, CPU 1020 MHz, combate contra la primera
Hydra en el barco. **Una sola consola y pocas partidas: las cifras orientan, no son exactas.** Entre tandas vecinas
hay ±5 FPS de ruido por la escena; con este método no se distinguen mejoras de menos de ~2-3 FPS.

Estas medidas se tomaron con binarios del árbol de trabajo. El NRO de un clon limpio, con los
shaders del propio build, se probó después (786 s, hasta la Hydra): 216 s de combate a 63,8 FPS, p99 21,8 ms y 0,27 % de
fotogramas de más de 25 ms, equivalente a los del árbol de trabajo.

## Dónde estamos (22-dic)

| Mismo criterio de medida, combate | FPS media | p10 |
|---|---|---|
| Primera medición nuestra | 34,8 | 28,9 |
| Con todo lo de abajo encendido (VSync desactivado) | 62,7 | 56,7 |

El port del autor daba ~39-42 FPS según su propio registro: **falta medirlo en el mismo tramo** antes de compararlo.

Con **VSync activado + Frame rate Máximo** (menú R + Más) la pantalla marca el paso: 115 s de combate en el barco,
6899 fotogramas, **59,2 FPS**, ~1,3 % de refrescos repetidos y 87 % de los segundos sin saltos (memoria a 1600 MHz
en esa partida). No son 60 estables: los segundos malos se concentran en pocos tramos y faltan otras zonas.

## 720p en portátil (23-dic, CPU 1020 / GPU 460 MHz)

Misma pelea del barco, resolución 720p, sin VSync:

| | FPS medios | Fotogramas > 25 ms | p99 |
|---|---:|---:|---:|
| FXAA, sin límite | 62,2-64,0 | 5,2 % / 1,5 % (con / sin la búsqueda del vídeo en marcha) | 32,4 / 26,8 ms |
| **Sin FXAA, límite de 60** (175 s) | **59,1** | **1,0 %** | 25,0 ms |

- Quitar el FXAA baja el paso final a pantalla de 2,2 a 1,0 ms de GPU. GPU total: p95 13,4 ms, máximo 14,2 (medias de 120 fotogramas).
- **Pendiente:** la cubierta del primer punto de guardado cae a **42 FPS**: 1.115 dibujos por fotograma y `Render` en 19,6 ms. Ahí manda
  el hilo de dibujo, no la resolución.

## Arreglos del 23-dic

- **Vídeo HD:** se veía ~0,7-1 s del vídeo pequeño porque el port buscaba el `HBINK` en la memoria. Ahora lo da `BinkOpen`
  (`perf/bink_hook.py`). Un intento anterior con el shader `movie.cfx` no sirvió: el juego nunca lo carga.
- **Límite de 60:** un fotograma tarde reiniciaba el plazo y el retraso no se recuperaba nunca (57,0 → 59,1 FPS en simulación con
  tiempos reales). Con VSync desactivado, además, se ignoraba.
- **Líquido del menú Power Up a franjas:** deko3d coloca las imágenes de 8 líneas o menos con ladrillos de un GOB y las describe con más,
  así que la GPU leía un GOB ajeno de cada dos. `img_make` pide ahora `DkTileSize_OneGob`. Comprobado contra una PS Vita real.

## Historia de versiones (momentos pesados, VSync desactivado)

| Versión | FPS media | p10 | `main` ms/fotograma |
|---|---|---|---|
| Port del autor | ~39-42 | — | — |
| + PGO | ~46 (otra partida) | 35 | ~19 |
| + LTO | 42,2 | 35,8 | 20,9 |
| + despacho indirecto por tabla | 46,3 | 38,9 | 19,1 |
| + cambios 2, 3, 4, 6 del recompilador y perfil PGO nuevo | **53,4** | **49,2** | **15,8** |

La última fila cambia código y perfil a la vez: no se sabe cuánto aporta cada uno. Reparto en esa versión (ms de CPU
por fotograma): `main` 15,8 · `Render` 10,7 · `copia dk` 8,4 · audio 5,5 · partículas 5,2.

## Qué sirvió (todo activado al compilar)

- PGO de los módulos recompilados (cada uno graba su perfil).
- `Particle Thread` en el núcleo 2 con prioridad `0x2A`. Ya es el valor por defecto; `data/tuning.txt` puede cambiarlo.
- Precarga de `shaders.pak` y quitar el diagnóstico periódico de imagen (paradas de ~9 s y ~6 s).
- `arc_dispatch` por tabla (antes: búsqueda binaria copiada dentro de cientos de funciones).
- Recompilador: registros S directos, NEON f32 con intrínsecos, guardar/releer solo lo vivo alrededor de
  llamadas y registros D en variables locales (`perf/0001-vitarecomp.patch`).
- Funciones a mano (partículas `81118b58` y NEON), `opt part` y `opt neon`: ver abajo.
- **Cola de copia** (`opt cola`): un solo aviso por sueño. Ver abajo.
- **Audio** (`opt audio`): `audio_out_thread` de 26,0 a 21,4 % de un núcleo (-18 %; 85 y 87 s en el barco), FPS igual
  (67,8 / 67,4) y sin fallos de sonido según quien jugaba. En la prueba de PC da lo mismo bit a bit sin FMA; si gcc
  funde multiplicación y suma, como puede pasar en la Switch, el reverb difiere como mucho en 3,6e-07.
- **VSync activado + Frame rate Máximo**: valor por defecto solo si no existe `vitart_options.ini`. El launcher, si
  guarda opciones antes, escribe las suyas (30 FPS) y se respetan.
- **Búsqueda del vídeo**: el tirón al arrancar vídeos era `hbink_find` recorriendo 1 GB (~2 s de un núcleo); con el
  primer arreglo, de 17 a ~3 saltos, pero tardaba ~10 s en encontrar el vídeo. La versión incluida (busca cerca del
  anterior cada 100 ms y barre todo solo al final, a trozos) **no está medida en consola**.
- `main` consultaba el `.ini` de controles en la SD cada 500 ms (~1,5 ms cada vez). Con el bit de `opt cola` ya no
  (cambiar el archivo exige reiniciar). No se midió por separado.

### Funciones a mano, fotograma a fotograma en el barco

| | apagadas | encendidas |
|---|---|---|
| a tiempo (<=16,9 ms) | 67 % | 77 % |
| FPS media | 61,1 | 63,2 |
| p95 / p99 ms | 20,5 / 23,4 | 19,9 / 23,0 |

Favorecen en 4 de 6 parejas; `main` por fotograma no baja (13,6 frente a 13,1). Sin fallos visibles.

### Cola de copia

El muestreador encontró un 25,5 % de las muestras de `Render` (~4 ms por fotograma) bloqueadas en el mutex de
`cq_wake`: `copia dk` perdía el núcleo 2 con el candado cogido. Ahora solo el primer aviso de cada sueño toma el mutex.
Dos pruebas juntas, 134 y 138 s de combate:

| | antes | ahora |
|---|---|---|
| p99 ms | 23,2 | 21,0 |
| fotogramas > 20 ms | 5,0 % | 2,7 % |
| fotogramas > 25 ms | 0,45 % | 0,05 % |
| `copia dk`, % de un núcleo | ~49 | ~35 |
| FPS media | 64,5 | 66,0 |

## Qué no sirvió o quedó apagado

- **Memoria a 1600 MHz** (CPU 1020, misma pelea, ~95 s por lado): sin diferencia. 65,9 → 66,1 FPS; `main` 12,9 → 12,6 ms
  y en el tercio más cargado 13,7 → 14,2. La RAM no es el freno.
- **4.º núcleo** (forwarder de 4 núcleos): nada demostrado.

  | En el 4.º núcleo | FPS normal → movido | segundos pesados por lado |
  |---|---|---|
  | audio | 53,1 → 54,3 | ~30 |
  | `copia dk` | 53,0 → 55,0 | 36 |
  | los dos | 53,8 → 53,1 | 72 / 29 |
  | partículas (0x2A) | **55,4 → 51,1** (p10 52,5 → 45,5) | 39 / 62 |

  Lo de audio y `copia dk` es ruido; partículas es peor en todas las parejas.
- **LEvent para despertar a `copia dk`**: la prueba en PC pasaba y en consola daba 24 FPS fijos (fotograma de 41,6 ms),
  también con una espera real en `cq_sync`. Se perdían avisos, sin saber por qué. Sustituido por mutex y condvar.
- LTO: sin diferencia apreciable.
- `-O2` y quitar `-fprofile-partial-training` (mirado en PC): descartados.
- `Particle Thread` en el núcleo 1: peor (~29 frente a ~36 FPS).
- `Particle Thread` con prioridad `0x28` (3 min, VSync desactivado): 62,1 → 63,6 FPS, 8 de 11 parejas, p99 igual. No
  concluye; se queda `0x2A`.
- Cachés de `Render` (`opt render`): 63,4 → 64,0 FPS, 7 de 11, sin fallos gráficos. No concluye; apagadas.
- FPCR con FZ+DN: no da los mismos resultados bit a bit (denormales). Apagado.
- Imports sin `host_import`: no se pudo validar en PC. Apagado; ganancia estimada 1-2 %.
- 39 bits y forwarder de 4 núcleos: ninguna diferencia medida por sí solos.
- VSync + Frame rate "60": usa el limitador del runtime, que no recupera tras un fotograma tarde (peor, simulado).

## Errores de método (para no repetirlos)

- El bloqueo de la cola se vio una noche y se **descartó midiendo otro candado** (`g_lock`, con espera casi cero). El
  bueno era el mutex de `cq_wake`.
- Una prueba en PC con la primitiva emulada (LEvent) dio por bueno algo que en consola fallaba. `perf/tests` usa las
  primitivas reales, y aun así no prueba el planificador de la Switch.
- Todo se midió con VSync desactivado hasta el final; el modo con VSync cambia qué significa "60 estables".
- Una sola tanda no basta: un cambio por vez, en la misma partida, y repetir lo que salga por debajo de ~2-3 FPS.
- Las muestras de `main` en lecturas de memoria (54,7 %) hicieron pensar que el límite era la RAM; subirla a 1600 no
  cambió nada. El muestreo por pausa puede tener sesgo.
- El primer script de las funciones a mano no ejecutaba la redirección: desde cero habrían quedado inertes sin error.
  `build.sh` ahora comprueba que estén en el ELF.

## Trampas

- PGO: el perfil depende de la ruta del C generado y de los números de línea. Cambiar una función la deja sin perfil.
- PGO: instrumentar solo los módulos del juego. Instrumentar el runtime deja la pantalla en negro.
- PGO: enlazar los módulos instrumentados con `ld -r`. Con `gcc -r` cada módulo lleva su libgcov privada y el
  comando `gcov` dice que grabó sin escribir nada.
- PGO: crear antes en la SD `switch/gow-nx/pgo/obj_gow1` y `pgo/modobj/{gow1,libc,libfios2}`; libgcov no las crea.
- El C generado lleva un parche de dt que el generador no aplica solo.
- El muestreador del port (`VITART_NX_PROF`) pausa hilos cada 4 ms: sirve para diagnosticar, no para medir FPS.
- Varias pilas del muestreador salen mal reconstruidas: confirmar con un contador antes de arreglar nada.
- `svcSleepThread(0)` solo cede a hilos de la misma prioridad.

## Dónde gasta el tiempo cada hilo

Muestreo solo en combate, con las funciones a mano:

- `main` (24 % parado): 94 % código recompilado, perfil muy plano: las 5 mayores suman el 19 % y las 16 mayores el 40 %.
- `Particle Thread` (68 % parado): la función a mano 35 % y su auxiliar 12,5 %.
- `Render` (64 % parado): `vk_draw_impl` 16 %, búsquedas `std::map` por cadena 2,9 %, `find_binding` 2,7 %.

`main` no espera nunca al candado del audio (NGS). La espera por `Particle Thread Done Event` era de ~0,5-1,7 ms por
fotograma y la de `Render Done` ~0,1 (4-7 en otros tramos), medidas antes de la cola nueva con un diagnóstico temporal
que no está en el build.

## Siguiente, por orden

1. Probar en consola el NRO salido de un clon limpio, incluida la búsqueda del vídeo.
2. Medir el port del autor en el mismo tramo, y otras zonas del juego.
3. Recortar un ~6 % más de coste (simulado: de 1,2 a 0,4 % de refrescos repetidos) y mirar los segundos con 4-11 saltos.
4. `wait_frame` (`hle_sys.cpp`) reinicia el plazo tras un fotograma tarde: arreglarlo daría ~+0,5 FPS (simulado).
5. Grabar un perfil PGO que cubra más zonas.
