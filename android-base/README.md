# Build sobre la base pública (sin el commit de vitaRT ni NVK)

El commit base de `patches/` (`63d899f` de vitaRT) no está publicado. Esta carpeta permite compilar el port
a partir de `runtime/` y `games/gow` del commit `6cc45a6` de `luisxl15/GOD-OF-WAR-HD-COLLECTION-ANDROID-PORT`.

- `0001-runtime-merged-on-6cc45a6.patch`: los parches del port fusionados a mano sobre esa base, más los cambios de abajo.
- `MERGE_NOTES.md`: cómo se resolvió cada conflicto.
- `scripts/`: build sin NVK (solo deko3d) y compilación de los módulos con PGO/LTO.

Este repositorio no contiene código, datos ni binarios del juego. Cada usuario usa su propia copia.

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
