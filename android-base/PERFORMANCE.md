# Rendimiento: lo investigado, lo medido y lo que falta

Para no repetir investigaciones. God of War (Vita), Switch portátil, CPU 1020 MHz, combate contra la primera
Hydra. Cada versión se midió en una sola partida: las cifras orientan, no son exactas.

## Resultados (momentos pesados)

| Versión | FPS media | p10 | `main` ms/fotograma |
|---|---|---|---|
| Port del autor | ~39-42 | — | — |
| + PGO | ~46 (otra partida) | 35 | ~19 |
| + LTO | 42,2 | 35,8 | 20,9 |
| + despacho indirecto por tabla | 46,3 | 38,9 | 19,1 |
| + cambios 2, 3, 4, 6 del recompilador y perfil PGO nuevo | **53,4** | **49,2** | **15,8** |

La última fila cambia código y perfil a la vez: no se sabe cuánto aporta cada uno.

Reparto en esa versión (ms de CPU por fotograma): `main` 15,8 · `Render` 10,7 · `copia dk` 8,4 ·
audio 5,5 · partículas 5,2. El fotograma dura ~18,8 ms: **quedan ~3 ms en que `main` espera**.

## Qué sirvió

- PGO de los módulos recompilados (cada uno graba su perfil).
- `Particle Thread` en el núcleo 2 con prioridad `0x2A` (`data/tuning.txt`).
- Precarga de `shaders.pak` y quitar el diagnóstico periódico de imagen (paradas de ~9 s y ~6 s).
- `arc_dispatch` por tabla (antes: búsqueda binaria copiada dentro de cientos de funciones).
- Recompilador: registros S directos, NEON f32 con intrínsecos, guardar/releer solo lo vivo alrededor de
  llamadas y registros D en variables locales (`perf/0001-vitarecomp.patch`).

## Qué no sirvió o quedó apagado

- LTO: sin diferencia apreciable.
- `Particle Thread` en el núcleo 1: peor (~29 frente a ~36 FPS).
- `copia dk` en el 4.º núcleo: sin diferencia (43,5 frente a 42,6).
- Candado del renderizador deko3d (`g_lock`): se midió la espera y es casi cero. Descartado.
- FPCR con FZ+DN: no da los mismos resultados bit a bit (denormales). Apagado.
- Imports sin `host_import`: no se pudo validar en PC. Apagado; ganancia estimada 1-2 %.
- 39 bits y forwarder de 4 núcleos: ninguna diferencia medida por sí solos.

## Trampas

- PGO: el perfil depende de la ruta del C generado y de los números de línea. Cambiar una función la deja sin perfil.
- PGO: instrumentar solo los módulos del juego. Instrumentar el runtime deja la pantalla en negro.
- PGO: enlazar los módulos instrumentados con `ld -r`. Con `gcc -r` cada módulo lleva su libgcov privada y el
  comando `gcov` dice que grabó sin escribir nada.
- PGO: crear antes en la SD `switch/gow-nx/pgo/obj_gow1` y `pgo/modobj/{gow1,libc,libfios2}`; libgcov no las crea.
- El C generado lleva un parche de dt que el generador no aplica solo.
- El muestreador del port (`VITART_NX_PROF`) pausa hilos cada 4 ms: sirve para diagnosticar, no para medir FPS.
- Varias pilas del muestreador salen mal reconstruidas: confirmar con un contador antes de arreglar nada.

## A qué espera `main` (medido el 22-dic, en combate a 53-58 FPS)

| Espera | ms por fotograma |
|---|---|
| `Particle Thread Done Event` (partículas) | ~0,5-1,7 |
| `Render Done` | ~0,1 (sube a 4-7 en otros tramos) |

El resto hasta los ~3 ms no sale de event flags: sin identificar. El despertar tarda 0,01 ms (no es el problema).

Núcleo 2, ms de CPU por fotograma: `copia dk` 8,4 + audio 5,5 + partículas 5,2 = **19,1**, más que los 16,7 de
60 FPS. Es el candidato para usar el 4.º núcleo (mover audio o `copia dk`), que antes no cambió nada porque el
límite era `main`. **Sin probar en estas condiciones.**

Primer A/B con el audio en el 4.º núcleo (barco e Hydra, ~30 s pesados por lado): 54,3 frente a 53,1 FPS.
Dentro del ruido: no concluye nada.

### 4.º núcleo con `main` ya en presupuesto (22-dic): sin mejora demostrada

| En el 4.º núcleo | FPS normal → movido | segundos pesados por lado |
|---|---|---|
| audio | 53,1 → 54,3 | ~30 |
| `copia dk` | 53,0 → 55,0 | 36 |
| los dos | 53,8 → 53,1 | 72 / 29 |

Es ruido: no se deja ninguno por defecto. La hipótesis de que el núcleo 2 (19 ms de trabajo) limita los 60
no se ha confirmado.

`Particle Thread` en el 4.º núcleo (prioridad 0x2A): **peor**, 55,4 → 51,1 FPS (p10 52,5 → 45,5; 39 / 62 s
pesados, peor en todas las parejas). Descartado. Las esperas de `main` en combate: partículas 1,4 ms,
`Render` 0,8 ms y ~0,9 ms sin identificar, por fotograma.

## Dónde gasta el tiempo cada hilo (muestreador, antes de los cambios 2, 3, 4 y 6; sesión entera)

- `main` activo: 95 % código recompilado del juego, 2,9 % funciones del sistema, 1,6 % libc. Los atajos en las
  funciones del sistema o los imports directos no pueden dar a `main` más de ~3 %.
- Perfil de `main` plano: la función mayor es el 5,3 % (`8110e65c`, matrices). Con `810b31ce` y `810b354e` (NEON)
  suman el 12,4 %.
- Hilo de partículas (`81117160`): lo domina una sola función, `81118b58`, el 18,5 % de las instrucciones del
  juego en el perfil PGO viejo. `main` espera a este hilo 1,4 ms por fotograma.
- `Render` activo: 38 % funciones del sistema, 28 % juego, 17 % renderizador. Hay búsquedas en mapas (3,8 %) y
  `content_hash` (2,5 %) evitables.

## Funciones a mano (partículas 81118b58 y NEON), medido fotograma a fotograma en el barco (22-dic)

| | apagadas | encendidas |
|---|---|---|
| a tiempo (<=16,9 ms) | 67 % | 77 % |
| FPS media | 61,1 | 63,2 |
| p95 / p99 ms | 20,5 / 23,4 | 19,9 / 23,0 |

Favorecen en 4 de 6 parejas; `main` por fotograma no baja (13,6 frente a 13,1). Sin fallos visibles.
Fotogramas lentos: no hay un pico periódico; son tramos en los que todos los hilos cuestan más (`main` +2,9 ms).

La medición de esperas (líneas `evwait` en el log) fue un diagnóstico temporal y **no está en el build**: se
anotaba en `evf_wait` (`hle_kernel.cpp`) el tiempo por hilo, evento y quién lo despertaba.

## Siguiente, por orden

1. A/B en consola de las cachés de `Render` (`opt render=1`).
2. Grabar un perfil nuevo que cubra más zonas.
3. A/B sin recompilar: `set Particle Thread=2,0x28`.
4. Abaratar `Render` (mapas, `content_hash`) para recortar la espera de `Render Done` (0,8 ms).
5. Medir los picos, no la media: para 60 estables el peor 1 % tiene que caber en 16,7 ms.
