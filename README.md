# God of War Collection NX — fork de rendimiento

**Fork de [gerisson1996/gow-collection-nx](https://github.com/gerisson1996/gow-collection-nx)**, el port de
*God of War* y *God of War II* (PS Vita) a Nintendo Switch. Todo el mérito del port es de sus autores.

## Objetivo

Pulir el funcionamiento y el rendimiento del port hasta llegar a **60 FPS estables sin overclock**
(portátil, CPU a 1020 MHz).

## Estado

**El objetivo todavía no se ha alcanzado.** En el combate contra la Hydra (*God of War*) estamos en ~42-45 FPS,
sin bajar de 30. Lo que limita es el hilo principal del juego: ~20 ms de trabajo por fotograma, frente a los
16,7 ms que permite 60 FPS.

Las mediciones son de pocas partidas en una sola consola: tómalas como orientación.

| Cambio | Efecto medido |
|---|---|
| Precarga de los shaders en RAM | parada de ~9 s al arrancar eliminada |
| Sin el diagnóstico periódico de imagen | parada de ~6 s eliminada |
| Prioridad de `Particle Thread` | +6 % de FPS y menos caídas |
| PGO del código recompilado | menos caídas: segundos bajo 30 FPS, de 4 % a 0 % |
| LTO | sin diferencia apreciable |
| 4.º núcleo (hilo `copia dk`) | sin diferencia |

## Qué hay de nuevo aquí

- Telemetría por red en tiempo real y reparto de hilos ajustable desde el PC (`tools/telemetry/`).
- Compilación sobre una base pública, sin NVK (solo deko3d): [android-base/README.md](android-base/README.md).

## Lo que sigue

Mejorar el código que genera el recompilador (las llamadas entre funciones), que es donde se va el tiempo del
hilo principal.

## Uso

Instalación, opciones y controles: la documentación del port original ([README.es.md](README.es.md)).

Este repositorio **no contiene el juego, sus datos ni binarios**. Necesitas tu propia copia.

## Aviso legal

Proyecto no oficial, sin relación con Sony, Santa Monica Studio ni los autores de vitaRT. *God of War* es marca de
sus propietarios. Aquí no se distribuye ni se enlaza el juego, sus datos, claves ni ejecutables compilados (un NRO
contiene código recompilado del juego: no lo compartas). Hace falta una copia propia; descifrarla puede estar
restringido según tu país.
