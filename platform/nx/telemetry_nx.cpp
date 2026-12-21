// Telemetria em tempo real (codigo nosso, nao do autor do port).
// Le sdmc:/switch/gow-nx/data/telemetry.txt ("ip:porta", p.ex. IP_DEL_PC:28771). Sem o arquivo, nao faz nada.
// A cada segundo manda ao PC, por TCP, uma linha JSON com: fps, tempo de quadro (medio e maximo), relogios
// (CPU/GPU/memoria) e, para cada thread conhecida, os ticks de CPU gastos em cada nucleo (svcGetInfo ThreadTickCount,
// firmware 13+), ja convertidos em fracao de tempo ocupado.
#include <switch.h>

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <mutex>
#include <string>

#include "nx_platform.h"
#include "vitart.h"


#include <cstdarg>
static void tl(const char *fmt, ...) { // diagnostico propio, sin pasar por vt::logf
    std::FILE *f = std::fopen("sdmc:/switch/gow-nx/logs/telemetria.txt", "a");
    if (!f) return;
    va_list ap; va_start(ap, fmt); std::vfprintf(f, fmt, ap); va_end(ap);
    std::fputc('\n', f); std::fclose(f);
}

namespace nxp {
namespace {
std::atomic<bool> g_started{false};
std::atomic<uint32_t> g_frames{0};
std::atomic<uint64_t> g_ms_sum_us{0};
std::atomic<uint32_t> g_ms_max_us{0};

std::mutex g_log_q_mutex;
std::deque<std::string> g_log_q;

struct Prev {
    unsigned handle = 0;
    uint64_t t[5] = {};   // ticks por nucleo 0..3 e total
    bool ok = false;
};

bool read_target(std::string &host, int &port) {
    const std::string cand[3] = {root_dir() + "/data/telemetry.txt", root_dir() + "/telemetry.txt", "sdmc:/switch/gow-nx/data/telemetry.txt"};
    std::FILE *f = nullptr;
    for (const std::string &c : cand) {
        f = std::fopen(c.c_str(), "r");
        if (f) { tl("leyendo %s", c.c_str()); vt::logf("telemetria: leyendo %s", c.c_str()); break; }
        tl("no se abre %s (errno %d)", c.c_str(), errno);
        vt::logf("telemetria: no se abre %s (errno %d)", c.c_str(), errno);
    }
    if (!f) return false;
    char buf[128] = {};
    const char *r = std::fgets(buf, sizeof buf, f);
    std::fclose(f);
    if (!r) return false;
    for (char *c = buf; *c; c++)
        if (*c == '\r' || *c == '\n' || *c == ' ') *c = 0;
    char *colon = std::strchr(buf, ':');
    if (!colon) return false;
    *colon = 0;
    host = buf;
    port = std::atoi(colon + 1);
    return !host.empty() && port > 0 && port < 65536;
}

int connect_to(const std::string &host, int port) {
    const int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    const int fl = fcntl(fd, F_GETFL, 0);
    fcntl(fd, F_SETFL, fl | O_NONBLOCK);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons((uint16_t)port);
    if (inet_pton(AF_INET, host.c_str(), &a.sin_addr) != 1) { close(fd); return -1; }
    const int rc = connect(fd, (sockaddr *)&a, sizeof a);
    if (rc != 0) {
        pollfd p{fd, POLLOUT, 0};
        if (poll(&p, 1, 2000) <= 0 || !(p.revents & POLLOUT)) { close(fd); return -1; }
    }
    fcntl(fd, F_SETFL, fl);
    timeval tv{0, 300000}; // envio com limite de 300 ms: nunca prende o jogo
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
    return fd;
}

uint32_t clock_mhz(PcvModuleId mod) {
    ClkrstSession s;
    u32 hz = 0;
    if (R_SUCCEEDED(clkrstOpenSession(&s, mod, 3))) clkrstGetClockRate(&s, &hz), clkrstCloseSession(&s);
    return hz / 1000000;
}

bool send_all(int fd, const char *p, size_t n) {
    while (n) {
        const ssize_t w = send(fd, p, n, 0);
        if (w <= 0) return false;
        p += w, n -= (size_t)w;
    }
    return true;
}

void loop() {
    tl("hilo iniciado");
    vt::logf("telemetria: hilo iniciado");
    std::string host;
    int port = 0;
    if (!read_target(host, port)) { tl("sin destino valido, termina"); vt::logf("telemetria: sin destino valido, termina"); return; }
    vt::logf("telemetria: destino %s:%d", host.c_str(), port);
    { const Result sr = socketInitializeDefault(); tl("socketInitialize rc=0x%x", (unsigned)sr); vt::logf("telemetria: socketInitialize rc=0x%x", (unsigned)sr); }
    const bool clk = R_SUCCEEDED(clkrstInitialize());
    const double freq = (double)armGetSystemTickFreq();
    int fd = -1;
    Prev prev[48];
    uint64_t t_last = armGetSystemTick();
    uint32_t seq = 0;
    for (;;) {
        svcSleepThread(1000000000ull);
        if (exit_requested()) break;
        const uint64_t now = armGetSystemTick();
        const double dt = (double)(now - t_last) / freq;
        t_last = now;
        const uint32_t fr = g_frames.exchange(0);
        const uint64_t sum = g_ms_sum_us.exchange(0);
        const uint32_t mx = g_ms_max_us.exchange(0);
        unsigned hs[48];
        char names[48][24];
        const unsigned n = telemetry_threads(hs, names, 48);
        char line[3072];
        int o = std::snprintf(line, sizeof line, "{\"seq\":%u,\"game\":\"%s\",\"dt\":%.3f,\"fps\":%.1f,\"ft_avg\":%.2f,\"ft_max\":%.1f",
                              seq++, game_name(), dt, dt > 0 ? fr / dt : 0.0, fr ? sum / 1000.0 / fr : 0.0, mx / 1000.0);
        if (clk)
            o += std::snprintf(line + o, sizeof line - o, ",\"cpu\":%u,\"gpu\":%u,\"mem\":%u", clock_mhz(PcvModuleId_CpuBus),
                               clock_mhz(PcvModuleId_GPU), clock_mhz(PcvModuleId_EMC));
        o += std::snprintf(line + o, sizeof line - o, ",\"tune\":\"%s\",\"th\":{", tune_state());
        double core_tot[4] = {};
        bool first = true;
        for (unsigned i = 0; i < n && i < 48 && o < (int)sizeof line - 160; i++) {
            u64 tk[5];
            bool ok = true;
            for (int c = 0; c < 4 && ok; c++) ok = R_SUCCEEDED(svcGetInfo(&tk[c], InfoType_ThreadTickCount, hs[i], c));
            ok = ok && R_SUCCEEDED(svcGetInfo(&tk[4], InfoType_ThreadTickCount, hs[i], UINT64_MAX));
            Prev &p = prev[i];
            if (ok && p.ok && p.handle == hs[i] && dt > 0) {
                double b[5];
                for (int c = 0; c < 5; c++) b[c] = (double)(tk[c] - p.t[c]) / freq / dt;
                for (int c = 0; c < 4; c++) core_tot[c] += b[c];
                if (b[4] > 0.005) { // so threads com mais de 0,5 % de uso
                    o += std::snprintf(line + o, sizeof line - o, "%s\"%s#%u\":[%.3f,%.3f,%.3f,%.3f,%.3f]", first ? "" : ",", names[i], i,
                                       b[0], b[1], b[2], b[3], b[4]);
                    first = false;
                }
            }
            if (ok) {
                p.handle = hs[i];
                for (int c = 0; c < 5; c++) p.t[c] = tk[c];
                p.ok = true;
            } else
                p.ok = false;
        }
        o += std::snprintf(line + o, sizeof line - o, "},\"core\":[%.3f,%.3f,%.3f,%.3f]}\n", core_tot[0], core_tot[1], core_tot[2], core_tot[3]);
        if (fd < 0) {
            static uint32_t esperar = 0;
            if (esperar > 0) { esperar--; continue; }
            fd = connect_to(host, port);
            if (fd < 0) { static int fallos = 0; if (fallos++ < 10) { tl("connect fallo (errno %d)", errno); vt::logf("telemetria: connect fallo (errno %d)", errno); } esperar = 4; continue; }
            tl("ligada a %s:%d", host.c_str(), port);
            vt::logf("telemetria: ligada a %s:%d", host.c_str(), port);
        }
        { // linhas do log acumuladas neste segundo
            std::deque<std::string> q;
            { const std::lock_guard<std::mutex> lk(g_log_q_mutex); q.swap(g_log_q); }
            std::string out;
            for (const std::string &l : q) {
                out += "{\"log\":\"";
                for (char c : l) {
                    if (c == '"' || c == '\\') out += '\\', out += c;
                    else if ((unsigned char)c < 0x20) out += ' ';
                    else out += c;
                }
                out += "\"}\n";
            }
            if (!out.empty() && !send_all(fd, out.data(), out.size())) { close(fd); fd = -1; continue; }
        }
        if (!send_all(fd, line, (size_t)o)) { tl("send fallo (errno %d)", errno); close(fd); fd = -1; }
        else {
            pollfd pr{fd, POLLIN, 0};
            if (poll(&pr, 1, 0) > 0 && (pr.revents & POLLIN)) {
                char cb[256];
                const ssize_t n = recv(fd, cb, sizeof cb - 1, 0);
                if (n <= 0) { close(fd); fd = -1; }
                else {
                    cb[n] = 0;
                    for (char *ln = std::strtok(cb, "\n"); ln; ln = std::strtok(nullptr, "\n")) { tl("cmd: %s", ln); live_tune(ln); }
                }
            }
        }
    }
    if (fd >= 0) close(fd);
}
} // namespace

void telemetry_log(const char *l) {
    const std::lock_guard<std::mutex> lk(g_log_q_mutex);
    if (g_log_q.size() < 4000) g_log_q.emplace_back(l);
}

void telemetry_frame(double ms) {
    bool exp = false;
    if (g_started.compare_exchange_strong(exp, true)) { tl("primer quadro: lanzo el hilo"); vt::spawn_detached([] { loop(); }, "telemetria"); }
    g_frames.fetch_add(1, std::memory_order_relaxed);
    const uint64_t us = (uint64_t)(ms * 1000.0);
    g_ms_sum_us.fetch_add(us, std::memory_order_relaxed);
    uint32_t cur = g_ms_max_us.load(std::memory_order_relaxed);
    while (us > cur && !g_ms_max_us.compare_exchange_weak(cur, (uint32_t)us, std::memory_order_relaxed)) {}
}

void telemetry_start() {}
} // namespace nxp
