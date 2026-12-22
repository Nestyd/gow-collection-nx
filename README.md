# God of War Collection NX — fork de rendimiento

**Fork de [gerisson1996/gow-collection-nx](https://github.com/gerisson1996/gow-collection-nx)**, el port de
*God of War* y *God of War II* (PS Vita) a Nintendo Switch. Todo el mérito del port es de sus autores.

## Objetivo

Pulir el funcionamiento y el rendimiento del port hasta llegar a **60 FPS estables sin overclock**
(portátil, CPU a 1020 MHz).

## Estado

**El objetivo todavía no se ha alcanzado.** En el combate contra la Hydra (*God of War*), con VSync desactivado, se
pasó de 34,8 FPS de media en la primera medición a 62,7; con VSync activado + Frame rate Máximo, 59,2 FPS y ~1,3 % de
refrescos repetidos. No son 60 estables y solo se ha medido esa zona.

Las mediciones son de pocas partidas en una sola consola: tómalas como orientación. *God of War* compilado desde un clon
limpio de este repositorio, con los shaders que genera el propio build, se probó en ella 13 minutos (hasta la Hydra), sin
fallos y con el mismo rendimiento. *God of War II* compila, pero todavía no se ha probado con estos cambios.

| Cambio | Efecto medido |
|---|---|
| Precarga de los shaders en RAM | parada de ~9 s al arrancar eliminada |
| Sin el diagnóstico periódico de imagen | parada de ~6 s eliminada |
| Prioridad de `Particle Thread` | +6 % de FPS y menos caídas |
| PGO del código recompilado | menos caídas: segundos bajo 30 FPS, de 4 % a 0 % |
| LTO | sin diferencia apreciable |
| Cola de copia con un aviso por sueño | p99 de 23,2 a 21,0 ms; fotogramas de más de 20 ms de 5,0 a 2,7 % |
| Audio rápido | hilo de sonido -18 % de CPU; FPS igual |
| 4.º núcleo (hilo `copia dk`) | sin diferencia |

## Qué hay de nuevo aquí

- Recompilador mejorado, funciones calientes reescritas, cola de copia y audio más baratos y perfil PGO, aplicados por el
  build ([android-base/PERFORMANCE.md](android-base/PERFORMANCE.md)).
- Telemetría por red en tiempo real y reparto de hilos ajustable desde el PC (`tools/telemetry/`).
- Compilación sobre una base pública, sin NVK (solo deko3d): [android-base/README.md](android-base/README.md).

## Lo que sigue

Medir otras zonas, probar *God of War II*, ampliar el perfil PGO y recortar el coste que queda. Todas
las mejoras salen solas de `android-base/build.sh`.

## Cómo compilarlo e instalarlo (Windows)

Necesitas tu propia copia de *God of War Collection* de PS Vita (**PCSA00126**, la americana, con su licencia),
[Docker Desktop](https://www.docker.com/products/docker-desktop), unos 12 GB libres y una Switch con *homebrew*.

1. Descarga este repositorio (**Code → Download ZIP**) y descomprímelo.
2. Arrastra el zip de tu copia sobre **`Compilar (Windows).bat`**, o haz doble clic en él y elígelo.
3. Espera: unos 12 minutos en el PC de pruebas, más la descarga de las herramientas la primera vez.
4. Copia la carpeta `switch` de `LISTO_PARA_LA_SD/sd` a la raíz de la tarjeta SD.
5. En la Switch, mantén **R** al abrir cualquier juego para entrar en el Homebrew Menu y elige **God of War** o
   **God of War II**. No lo abras desde el Álbum.

No hay que jugar para generar los shaders ni ajustar nada: sale todo de tu copia. No compartas la carpeta resultante,
porque contiene tu juego. Linux, macOS y opciones avanzadas: [android-base/README.md](android-base/README.md).

**Sin launcher.** Aquí cada juego es un NRO independiente. El launcher del port original no se compila; si lo usas por tu
cuenta, ten en cuenta que su actualizador descarga las versiones de su autor.

Opciones y controles dentro del juego (**R + Más**): la documentación del port original ([README.es.md](README.es.md)).

Este repositorio **no contiene el juego, sus datos ni binarios**. Necesitas tu propia copia.

## Aviso legal

Proyecto no oficial, sin relación con Sony, Santa Monica Studio ni los autores de vitaRT. *God of War* es marca de
sus propietarios. Aquí no se distribuye ni se enlaza el juego, sus datos, claves ni ejecutables compilados (un NRO
contiene código recompilado del juego: no lo compartas). Hace falta una copia propia; descifrarla puede estar
restringido según tu país.
