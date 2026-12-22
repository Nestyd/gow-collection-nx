// Formateo y anillo de la telemetria sin dependencias de libnx (probado en PC: test/tel_test.cpp).
#pragma once
#include <atomic>
#include <cstdint>
#include <cstdio>

namespace tel {
// Duracion de cada fotograma presentado, en decimas de ms. Un productor (el hilo que presenta: dos escrituras, sin
// bloqueos ni memoria) y un consumidor (el hilo de telemetria).
struct FrameRing {
    static constexpr uint32_t N = 256;
    std::atomic<uint32_t> v[N]{};
    std::atomic<uint32_t> head{0};
    void push(uint32_t tenths) {
        const uint32_t h = head.load(std::memory_order_relaxed);
        v[h % N].store(tenths, std::memory_order_relaxed);
        head.store(h + 1, std::memory_order_release);
    }
    // Copia en out los fotogramas nuevos desde *tail (como mucho los N ultimos) y avanza *tail.
    uint32_t drain(uint32_t *tail, uint32_t *out) {
        const uint32_t h = head.load(std::memory_order_acquire);
        if (h - *tail > N) *tail = h - N;
        uint32_t n = 0;
        for (; *tail != h; ++*tail) out[n++] = v[*tail % N].load(std::memory_order_relaxed);
        return n;
    }
};
// Escribe ,"f":[a,b,...] en buf. Devuelve lo escrito; no escribe nada si no cabe entero.
inline int format_frames(char *buf, size_t cap, const uint32_t *f, uint32_t n) {
    if (cap < 8 + 11 * (size_t)n) return 0;
    int o = std::snprintf(buf, cap, ",\"f\":[");
    for (uint32_t i = 0; i < n; i++) o += std::snprintf(buf + o, cap - o, "%s%u", i ? "," : "", f[i]);
    o += std::snprintf(buf + o, cap - o, "]");
    return o;
}
inline int format_temp(char *buf, size_t cap, float soc, float pcb) {
    const int n = std::snprintf(buf, cap, ",\"temp\":[%.1f,%.1f]", soc, pcb);
    return n > 0 && (size_t)n < cap ? n : 0;
}
} // namespace tel
