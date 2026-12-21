# MERGE_NOTES: gow-collection-nx sobre gow-android-full@6cc45a6

Base: `git archive 6cc45a6 runtime/vitart runtime/arm games/gow` (extraído en `_up/`), parches aplicados con `git apply --reject`.
`_up/` conserva los `*.rej` originales como registro. El árbol final está en `build/src/{vitart,arm,gow,nx}` (copiado igual que
`scripts/setup.sh`, con las exclusiones de archivos solo-PC; `nx` = `platform/nx/*` sin cambios). Se regenera con `_tools/assemble.sh`.

IMPORTANTE: la base 6cc45a6 NO es el vitaRT de Windows: es el port Android. Ya trae partes del port Switch (gxm_dk.cpp, hilo de
grabación, copias por compute, etc.), cabeceras `windows.h` protegidas con `#ifdef _WIN32` y un `plat.h` para el resto. Por eso, además
de los 56 trozos rechazados, hubo que adaptar sitios que NO estaban en los .rej (sección final) para que el Switch use el shim.

## 0001 (49 trozos rechazados)
### core.cpp (11)
1. includes (l.3): añadido rama `__SWITCH__` (switch.h, pthread, nx_platform.h) antes de `_WIN32`/plat.h. Sin dudas.
2. log (l.30): buffer asíncrono + `log_flush` para Switch; `log_flush` genérico en el resto; `logf` en Switch no escribe a stderr. En la base `logf` tenía rama Android: conservada (`#elif __ANDROID__`). Sin dudas.
3. mem_init (l.235): el `#endif` que cierra el `#else` de `__SWITCH__` (rama Switch ya aplicada) tras la rama POSIX. Sin dudas.
4. `struct Module` (l.281): `void *lib` en Switch. Sin dudas.
5. `load_module` (l.448): módulos estáticos del NRO vía `nxp::find_module`; la rama Windows/dlopen queda en `#else`. Además `dladdr` excluido en Switch (era `#ifndef _WIN32` de Android).
6. perfilador (l.614): stubs `prof_register`/`high_res_timer`/`prof_start` en Switch (rama `#ifdef __SWITCH__ / #elif _WIN32`).
7. `#endif` del perfilador (l.694): ya cubierto por 6 (la base lo tenía como `#ifdef _WIN32` ... `#endif`).
8. `exec_main_module` (l.795 y l.829): Switch sale del proceso (`nxp::request_exit/hard_exit`); Windows y POSIX/Android intactos.
9. `installed_args` (l.853): rama Switch con `sdmc:/switch/gow-nx/...`. DUDA menor: la base no tiene el atajo `gow1`/`gow2` por argv ni el parámetro `jogo`; la firma es `installed_args(argv0)` y usa `nxp::game_name()`.
10. `main` (l.882): `nxp::init/register_main_thread`, args instalados, `log_start_async`, `nxp::set_clocks`; omitido el `jogo_direto` (no existe en la base). `AllocConsole` ya estaba en `#ifdef _WIN32`.
11. `map_region` (fuera de .rej): `mprotect` excluido en Switch (la ventana del guest ya viene reservada por `nxp::guest_window`).

### gxm_backend.cpp (2)
12. `backend_name` + `Backend::deko3d` (l.28): aplicado.
13. `init`/`TO` (l.48): rama Switch (deko3d si `renderer=deko3d`, si no Vulkan/NVK); `TO` con `dk::` en Switch. El código PC queda tras el `return` (inalcanzable). Sin dudas.

### gxm_vk.h (1)
14. `Stats` + `Backend::deko3d`: añadidos `rec_ns`, `sync_ns` y el enum. `direct_reads` ya existía en la base.

### hle_kernel.cpp (1)
15. `#include "nx_platform.h"` y `<atomic>`.

### hle_io.cpp (2)
16. Búferes de rebote `bounced_pio` y contadores `g_io_*` (l.700).
17. `pio()` (l.706/714): rama Switch con rebote; la base tenía además rama POSIX `#ifndef _WIN32` (Android): quedó como `#elif !defined(_WIN32)`. `sceIoRead/Write` ya usaban `bounced_pio`. Sin dudas.

### hle_gxm.cpp (8)
18. `texpack_worker` (l.537): la cabecera vieja (`std::thread` + semáforo) se convirtió en el cuerpo del worker; `texpack_start` nuevo ya estaba aplicado.
19. `g_n_cpu_attr/g_n_draws_hle` (l.702): declarados; incrementados y logueados (solo diagnóstico).
20-23. `vk_draw_impl` (l.1203, 1280, 1321, 1488): la base ya tiene el equivalente (vectores `thread_local`, `tex_tls`, `keep`, `pbr_prog`). NO se aplicó el cambio a `lay_locs`/`s_*` estáticos. Sí se añadió lo que faltaba: `guest_data[16]`, `pinfo_v` y el bloque `d.guest_mask` (lo necesita gxm_dk.cpp y `ring_put_g`).
24. `gxm_present` (l.1569): `PTRACE("pbr ok")` y presupuesto de texpack: la base ya usa `texpack_orcamento()`; el valor por defecto pasa a 384 MB en Switch (1536 en el resto; `VITART_TEXPACK_MB` manda).
25. `gxm_present` (l.1626): log de `leituras diretas`/hilo de grabación/CPU-attrs; en Switch `window_closed` hace `nxp::hard_exit(0)` sin `gvk::shutdown`.

### gxm_vk.cpp (24)
26. includes (l.6): upload_copy, fragment_effects, fsr/nv12/snap shaders, nx_menu, volk/vulkan/shim, `<functional>/<thread>/<condition_variable>/<cmath>`; + `extern vt::g_guest` (en Android lo daba plat.h).
27. `g_rp_clr` (l.54): UNIFICADO con `g_rp_clear` de la base (mismo propósito, ya se crea y destruye); se renombró el uso aplicado `g_rp_clr`→`g_rp_clear`. DUDA: ver abajo (ZCULL).
28. `g_hwnd` (l.61): `void *` en Switch.
29. escala (l.76): `scale_auto/scale_now/host_w` float, `scaled()`, `vk_halfpix()`, `g_drs_*_pub`, `g_ppool/kPQ`, `now_ns` con `armGetSystemTick`, declaraciones adelantadas `seg_*`/`rec_sync`. La rama `vt_now_ns` (plat.h/Android) excluida en Switch.
30. `barrier()` (l.239): `rec_sync()` al inicio.
31. `pass_layouts` (l.303): NO aplicado. La base ya lleva el alvo a `COLOR/DEPTH_ATTACHMENT` justo antes de abrir el pase (con `seg_begin(kSegLayoutPasse)`) en `draw`. Sin dudas.
32. `frame_begin` (l.382): descriptores de uniformes persistentes por slot + `snapcs_reset_slot()`.
33. `ring_put` (l.452): `upload_copy`; nuevo `ring_put_g` (copia diferida al hilo de grabación). DUDA: sin hilo, vértices/índices del guest siguen por `ring_put_guest` (caché de copia única de la base), los uniforms por `ring_put`.
34. `get_target` (l.467): `scaled()`. El parche también quitaba `TRANSFER_DST` de la profundidad (condición de NVK para ZCULL): NO aplicado, porque `flush_clear` de la base usa `vkCmdClearDepthStencilImage`. Igual en `refazer_alvos` (trozo 49).
35. `create_swapchain` (l.907): tamaño de la NWindow en Switch, `minImageCount + 2`.
36. `create_swapchain` (l.946): `VK_STEP`, `g_swap_n/g_swap_mode` y log.
37. `target_kind` + `sync_copies` (l.1049).
38. NV12→RGBA (l.1144): `set_video_frame_nv12`, `nv12_init`, `nv12_to_rgba` copiados tal cual.
39-42. `present` (l.1163, 1203, 1222, 1261): reescrita sobre la `present` de la base: espera de fence/adquisición sin `g_lock`, `drs_tick`, `nxmenu` con bucle de repetición, NV12, FSR (`fsr_run`), recorte de borde (`ex/ey`), `overlay_menu`. Mantiene las ramas Android de la base. DUDA: el parche tenía una barrera TRANSFER→TRANSFER entre el clear y el blit del swapchain que esta base no tiene; no la añadí.
43-45. `init` (l.1277, 1361, 1416): `volkInitializeCustom/LoadInstanceOnly/LoadDevice`, extensión `VK_NN_vi_surface`, log de GPUs, `VK_STEP`s. El `g_rp_clr` de 1416 ya existía como `g_rp_clear`.
46. `draw` pre-lectura (l.2000): lectura directa de otros alvos: se mantiene la versión de la base (equivalente, con `VITART_VK_COPIAS`).
47. `draw` anillo (l.2081): `ring_put_g` con `RecCopy cps[19]` y `guest_mask`.
48. `draw` inicio de pase y viewport (l.2125): pase por `RecOp kind=1` (con `clear`/`clear_stencil` añadidos a `RecOp` para conservar la limpieza diferida de profundidad de la base), banderas `cs_ok/flags/itype`, `rsy` por eje.
49. `refazer_alvos` (l.2280): `scaled()`.

## 0003 (7 trozos rechazados), game_options.cpp
50. `#include "nx_platform.h"` en Switch.
51. `struct Options`: campos upscaler/sharp/aa/aniso/gamma/sat/vib/dither/scale_dock/drs/lang/fgen, `scale_f`, `g_req_save`.
52. `g_profile30_applied`, `apply_fps_counter()`, `g_req_resd`.
53. `save()`: lista `nossas` con `KRES` y claves nuevas.
54. `save()`: escribe upscaler/sharpness/AA/aniso/gamma/saturación/vibrance/debanding/resolution_docked/dynamic_resolution/language/frame_generation/fg_flow/perfil 30 fps.
55. `load()`: `KRES`, rango `<=6`, lectura de las claves nuevas y de `nx_gow2_30fps_v1`.
56. `restart_process()`: en Switch cierra el juego (`nxp::request_exit`). DUDA: `dynamic_resolution=` se escribe pero (igual que en el parche) `load()` no lo lee: `drs` queda siempre en false.

## Adaptaciones fuera de los .rej (necesarias por ser base Android)
- `#ifdef _WIN32` → `#if defined(_WIN32) || defined(__SWITCH__)` en los includes de `windows.h`/`io.h` y en las rutas que usan `GetAsyncKeyState`, `GetTickCount64`, `VirtualQuery`, `SetThreadPriority`, `PlaySoundA`, `GetSystemMetrics` (shim de nx): gxm_backend, gxm_overlay, hle_io, hle_sys, input_map, gow/{enemy_hp,gow_profile,kbm_icons,game_options}.
- `#if defined(__aarch64__)` → `... && !defined(__SWITCH__)` solo en los `now_ns` de gxm_vk/hle_gxm (`vt_now_ns` viene de plat.h, que Switch no incluye).

## Sin resolver con certeza
Ninguno bloquea la compilación. A revisar en pruebas reales: (a) profundidad sin `TRANSFER_DST` (ZCULL de NVK) no aplicado (34); (b) barrera clear→blit del swapchain no añadida (39-42); (c) `drs` no se lee del ini (56); (d) `installed_args` sin atajo `gow1/gow2` (9); (e) nada probado en ejecución ni enlazado (faltan `build/mod/*.o`).
