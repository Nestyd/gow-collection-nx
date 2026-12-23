// Camada do Switch: ver nx_platform.h.
#include "nx_platform.h"
#include "vitart.h"

#include <switch.h>
#include <pthread.h>

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <csignal>
#include <exception>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <memory>
#include <mutex>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

#ifndef GOW_GAME
#define GOW_GAME "gow1"
#endif

// Mais heap para o processo: o NRO roda como aplicativo (Eden, ou title override no console).
extern "C" {
u32 __nx_applet_type = AppletType_Default;
// Sem console de texto: o vitart registra em arquivo.
}

extern "C" int main(int, char **);
namespace gvk { // gxm_backend.cpp / gxm_dk.cpp
void set_gfx(uint32_t id, uint32_t v);
uint32_t gfx(uint32_t id);
void set_gpu_diag(bool on);
namespace dk { void dump_draws(); void hide_draws(int a, int b); void set_tile(uint32_t n); uint32_t tile(); }
}
namespace nxp {
namespace {
std::atomic<bool> g_exit{false};
std::string g_root = "sdmc:/switch/gow-nx";
uint8_t *g_window = nullptr;

constexpr uint64_t kGuestLo = 0x80000000ull;
constexpr uint64_t kGuestHi = 0xC0000000ull; // faixas do vitart: módulos em 0x81..., alocadores até 0xC0000000
} // namespace

// Saídas que não passam pelo hard_exit (abort, exit, exceção C++ sem catch) voltam ao hbloader, que descarrega o NRO
// com as outras threads ainda rodando: a próxima que acordar cai em código desmapeado (Instruction Abort, 2168-0001)
// e nem o tratador de exceções roda. Aqui elas viram hard_exit, que grava o motivo no log e encerra o processo.
[[noreturn]] void hard_exit(int code);
static void saida_inesperada(const char *por, int code) {
    vt::logf("nx: saída inesperada: %s", por);
    hard_exit(code);
}
static void instalar_saidas() {
    std::set_terminate([] {
        const char *what = "exceção desconhecida";
        static char buf[200];
        if (std::exception_ptr e = std::current_exception()) {
            try { std::rethrow_exception(e); }
            catch (const std::exception &x) { std::snprintf(buf, sizeof buf, "exceção C++ sem tratamento: %s", x.what()), what = buf; }
            catch (...) {}
        } else what = "std::terminate";
        saida_inesperada(what, 134);
    });
    std::signal(SIGABRT, [](int) { saida_inesperada("abort()", 134); });
    std::atexit([] { saida_inesperada("exit() fora do hard_exit", 1); });
}

void init() {
    instalar_saidas();
    // NVK (Mesa): sem cache de shaders em disco (pediria usuário/HOME) e sem cache de pipelines do Mesa.
#ifdef GOW_PGO_GEN
    setenv("GCOV_PREFIX", "sdmc:/switch/gow-nx/pgo", 1); // perfiles: pgo/obj_gow1 y pgo/modobj/<modulo>
    setenv("GCOV_PREFIX_STRIP", "3", 1);                 // quita /w/port-pgo/build
#endif
    setenv("VITART_NX_PROF", "0", 1); // sem amostrador (pausava main/Render a cada 4 ms)
    setenv("MESA_SHADER_CACHE_DISABLE", "true", 1);
    setenv("MESA_GLSL_CACHE_DISABLE", "true", 1);
    // O NVK só expõe GPUs Maxwell (o Tegra X1 é GM20B) com esta variável; sem ela vkEnumeratePhysicalDevices dá 0.
    setenv("NVK_I_WANT_A_BROKEN_VULKAN_DRIVER", "1", 1);
#ifdef GOW_NO_NVK
    setenv("VITART_RENDERER", "deko3d", 1); // build sem NVK: so deko3d
#endif
    // Teste A/B sem recompilar: nvk_debug.txt na pasta do jogo vira NVK_DEBUG (ex.: "no_zcull,no_compression").
    if (std::FILE *f = std::fopen((g_root + "/nvk_debug.txt").c_str(), "r")) {
        char buf[128] = {};
        if (std::fgets(buf, sizeof buf, f)) {
            for (char *c = buf; *c; c++)
                if (*c == 13 || *c == 10) *c = 0;
            if (buf[0]) setenv("NVK_DEBUG", buf, 1);
        }
        std::fclose(f);
    }
    // As mensagens do Mesa (mesa_loge) vão para o stderr: guardar em logs/mesa.txt.
    {
        const std::string p = g_root + "/logs/mesa.txt";
        // Com buffer: sem ele cada linha do log vira uma escrita no cartão SD (o vitart já grava o seu log à parte).
        if (std::FILE *f = std::freopen(p.c_str(), "w", stderr)) setvbuf(f, nullptr, _IOFBF, 1 << 16);
    }
    appletLockExit(); // o HOME não mata o processo sem o jogo fechar os arquivos
    appletSetFocusHandlingMode(AppletFocusHandlingMode_NoSuspend);
    // Sem ApmCpuBoostMode_FastLoad: ele sobe a CPU para 1785 MHz mas derruba a GPU para 76,8 MHz.
    // set_clocks() vem depois de abrir o log (core.cpp), senão a linha dos relógios se perde.
}

// Relógios de fábrica: o NRO não mexe em CPU/GPU/memória (nada de overclock); só registra os valores do sistema.
void log_clocks();
static u32 g_reaplicado = 0; // vezes que o sistema baixou a GPU e o jogo subiu de novo
void set_clocks() {
    vt::logf("nx: relógios de fábrica (sem overclock)");
    log_clocks();
}

// Relógios atuais (CPU, GPU, memória) no log: mostra se o overclock está valendo durante o jogo.
void log_clocks() {
    if (R_FAILED(clkrstInitialize())) return;
    auto get = [](PcvModuleId mod) -> u32 {
        ClkrstSession s;
        u32 hz = 0;
        if (R_SUCCEEDED(clkrstOpenSession(&s, mod, 3))) clkrstGetClockRate(&s, &hz), clkrstCloseSession(&s);
        return hz / 1000000;
    };
    const u32 cpu = get(PcvModuleId_CpuBus), gpu = get(PcvModuleId_GPU), emc = get(PcvModuleId_EMC);
    clkrstExit(); // contado por referência: a sessão aberta por gpu_720p continua valendo
    vt::logf("nx: relógios agora: CPU %u MHz, GPU %u MHz, memória %u MHz (GPU reaplicada %u vezes)", cpu, gpu, emc,
             g_reaplicado);
}

// GPU 460,8 MHz (perfil oficial do portátil, não é overclock) só com a resolução 720p no modo portátil.
// Chamado a cada quadro: só fala com o clkrst quando muda o pedido ou o modo. Ao sair do 720p volta ao relógio de antes.
static u32 g_gpu_antes = 0; // 0 = não mexemos na GPU
static u32 gpu_rate() {
    u32 hz = 0;
    ClkrstSession s;
    if (R_SUCCEEDED(clkrstOpenSession(&s, PcvModuleId_GPU, 3))) clkrstGetClockRate(&s, &hz), clkrstCloseSession(&s);
    return hz;
}
static Result gpu_set(u32 hz) {
    ClkrstSession s;
    Result rc = clkrstOpenSession(&s, PcvModuleId_GPU, 3);
    if (R_SUCCEEDED(rc)) rc = clkrstSetClockRate(&s, hz), clkrstCloseSession(&s);
    return rc;
}
bool docked() { return appletGetOperationMode() == AppletOperationMode_Console; }
// Perfis oficiais do apm (modo Normal = portátil): 0x92220007 = CPU 1020 / GPU 307,2 / mem 1331,
// 0x92220008 = CPU 1020 / GPU 460,8 / mem 1331. Com o perfil o sistema para de devolver a GPU a 307 MHz;
// o clkrst fica como reforço (o sistema reaplicava o perfil dele e derrubava o clkrst a cada poucos segundos).
static constexpr u32 kPerf307 = 0x92220007u, kPerf460 = 0x92220008u;
static bool g_apm_ok = false, g_apm_mexeu = false, g_clk_ok = false;
static void apm_perfil(bool alto) {
    if (!g_apm_ok) {
        const Result rc = apmInitialize();
        g_apm_ok = R_SUCCEEDED(rc);
        if (!g_apm_ok) {
            static int n = 0;
            if (n++ < 2) vt::logf("nx: apm indisponível (rc 0x%x); só clkrst", rc);
            return;
        }
    }
    u32 antes = 0;
    apmGetPerformanceConfiguration(ApmPerformanceMode_Normal, &antes);
    const Result rc = apmSetPerformanceConfiguration(ApmPerformanceMode_Normal, alto ? kPerf460 : kPerf307);
    u32 depois = 0;
    apmGetPerformanceConfiguration(ApmPerformanceMode_Normal, &depois);
    if (R_SUCCEEDED(rc)) g_apm_mexeu = alto;
    vt::logf("nx: apm portátil: perfil 0x%x -> 0x%x (rc 0x%x)", antes, depois, rc);
}
// Chamado a cada quadro; confere a GPU a cada 15 quadros (~0,25 s) e aplica de novo se o sistema baixou.
void gpu_720p(bool on) {
    static int ultimo = -1;
    static uint32_t quadros = 0;
    static int erros = 0;
    const bool portatil = appletGetOperationMode() == AppletOperationMode_Handheld;
    const int estado = (on ? 1 : 0) | (portatil ? 2 : 0);
    const bool conferir = on && portatil && ++quadros >= 15;
    if (estado == ultimo && !conferir) return;
    if (conferir) quadros = 0;
    const bool mudou = estado != ultimo;
    ultimo = estado;
    if (mudou && on) apm_perfil(true); // vale só para o modo portátil; na base o sistema segue em 768 MHz
    if (!g_clk_ok) {
        if (R_FAILED(clkrstInitialize())) {
            if (erros++ < 3) vt::logf("nx: clkrst indisponível");
            return;
        }
        g_clk_ok = true;
    }
    const u32 agora = gpu_rate();
    if (on && portatil) {
        if (agora < 460800000u) {
            if (!g_gpu_antes) g_gpu_antes = agora;
            const Result rc = gpu_set(460800000u);
            const u32 depois = gpu_rate();
            if (!mudou) ++g_reaplicado;
            if (mudou || g_reaplicado <= 3 || g_reaplicado % 100 == 0)
                vt::logf("nx: portátil: GPU %u -> %u MHz (rc 0x%x)%s", agora / 1000000, depois / 1000000, rc,
                         mudou ? "" : " [reaplicado]");
        } else if (mudou) vt::logf("nx: portátil: GPU já em %u MHz", agora / 1000000);
    } else if (g_gpu_antes) {
        // no dock o sistema troca o perfil sozinho (768 MHz); no portátil volta ao valor de antes
        if (portatil) gpu_set(g_gpu_antes);
        vt::logf("nx: GPU de volta a %u MHz", gpu_rate() / 1000000);
        g_gpu_antes = 0;
    }
}
static void gpu_restaurar() {
    if (g_apm_mexeu) apmSetPerformanceConfiguration(ApmPerformanceMode_Normal, kPerf307);
    if (!g_gpu_antes || appletGetOperationMode() != AppletOperationMode_Handheld) return;
    if (g_clk_ok || R_SUCCEEDED(clkrstInitialize())) gpu_set(g_gpu_antes);
}

uint8_t *guest_window() {
    if (g_window) return g_window;
    const size_t size = (size_t)(kGuestHi - kGuestLo);
    u64 total = 0, used = 0;
    svcGetInfo(&total, InfoType_TotalMemorySize, CUR_PROCESS_HANDLE, 0);
    svcGetInfo(&used, InfoType_UsedMemorySize, CUR_PROCESS_HANDLE, 0);
    vt::logf("nx: memória do processo: %llu MiB total, %llu MiB usados; pedindo %zu MiB", (unsigned long long)(total >> 20),
             (unsigned long long)(used >> 20), size >> 20);
    void *p = aligned_alloc(0x10000, size);
    vt::logf("nx: bloco do guest em %p", p);
    if (!p) {
        vt::logf("nx: sem %zu MiB para a memória do guest", size >> 20);
        return nullptr;
    }
    std::memset(p, 0, size);
    g_window = static_cast<uint8_t *>(p) - kGuestLo;
    vt::logf("nx: memória do guest: %zu MiB em %p (0x%08llx..0x%08llx)", size >> 20, p, kGuestLo, kGuestHi);
    return g_window;
}

const std::string &root_dir() { return g_root; }
uint8_t *g_window_base() { return g_window; }
const char *game_name() { return GOW_GAME; }

void request_exit() { g_exit = true; }
bool exit_requested() { return g_exit; }

// std::exit com o jogo, o som, o vídeo e a gravação Vulkan ainda rodando destruía objetos estáticos e o Vulkan
// por baixo dessas threads: o fechamento pelo HOME travava ou dava erro. Aqui só os arquivos são gravados
// (logs e saves no cartão) e o processo termina pelo kernel, que libera GPU, som e serviços sozinho.
[[noreturn]] void hard_exit(int code) {
    static std::atomic<bool> once{false};
    if (once.exchange(true)) for (;;) svcSleepThread(1000000000ll); // outra thread já está saindo
    vt::logf("nx: saindo (código %d)", code);
    gpu_restaurar();
    vt::log_flush();
    std::fflush(nullptr);
    fsdevUnmountAll();
    appletUnlockExit();
    svcExitProcess();
    for (;;) svcSleepThread(1000000000ll);
}

bool applet_loop() {
    if (!appletMainLoop()) g_exit = true;
    return !g_exit;
}

} // namespace nxp

// port-hot: interruptores de las optimizaciones (fuera de todo namespace: enlace C global).
#ifndef ARC_HOT_DEFAULT
#define ARC_HOT_DEFAULT 219 // todo encendido menos las caches de Render (4) y nocomp (32)
#endif
extern "C" { volatile uint32_t arc_hot_flags = ARC_HOT_DEFAULT; volatile uint32_t arc_bink_open = 0; }

// ------------------------------------------------------------------------- threads
namespace {
struct ThreadStart {
    std::function<void()> fn;
    std::string name;
};
std::atomic<unsigned> g_next_core{0};
// Threads conhecidas, para o vigia poder pausar cada uma e ver onde está (nxp::dump_threads).
struct KnownThread { Handle h; std::string name; s32 base_prio; };
std::mutex g_known_mutex;
std::vector<KnownThread> g_known;
void register_current(const std::string &name, s32 base_prio = -1) {
    const std::lock_guard<std::mutex> lock(g_known_mutex);
    const Handle h = threadGetCurHandle();
    if (base_prio < 0) { base_prio = 0x2C; svcGetThreadPriority(&base_prio, h); }
    for (KnownThread &k : g_known)
        if (k.h == h) { k.name = name; k.base_prio = base_prio; return; } // thread reaproveitada: troca nome e prioridade base
    g_known.push_back({h, name, base_prio});
}
// Threads que terminaram a tarefa e esperam outra. No libnx uma thread destacada que termina não devolve a pilha
// nem o objeto da thread: cada tarefa curta (busca do HBINK a cada vídeo, carga de som, material PBR) gastava 4 MiB
// para sempre, até o "pthread_create falhou (12)". Agora a thread que acaba fica parada aqui e pega a próxima tarefa.
struct Parked {
    std::function<void()> fn;
    std::string name;
    bool has = false;
    std::condition_variable cv;
};
std::mutex g_pool_mutex;
std::vector<Parked *> g_parked;
void apply_thread_profile(Handle me, const std::string &name, s32 base_prio);
void *thread_entry(void *arg) {
    std::function<void()> fn;
    std::string name;
    {
        std::unique_ptr<ThreadStart> s(static_cast<ThreadStart *>(arg));
        fn = std::move(s->fn), name = std::move(s->name);
    }
    const Handle me = threadGetCurHandle();
    s32 base_prio = 0x2C;
    svcGetThreadPriority(&base_prio, me);
    Parked slot;
    for (;;) {
        apply_thread_profile(me, name, base_prio);
        register_current(name, base_prio);
        fn();
        fn = nullptr;
        std::unique_lock<std::mutex> l(g_pool_mutex);
        g_parked.push_back(&slot);
        slot.cv.wait(l, [&] { return slot.has; });
        slot.has = false;
        fn = std::move(slot.fn), name = std::move(slot.name);
    }
}
// Ajuste de hilos sin recompilar (codigo nuestro): data/tuning.txt, una linea por hilo: "nombre=nucleo[,prioridad]"
// p.ej. "Particle Thread=1" o "audio_out_thread=1,0x28". Sin archivo, o hilo sin linea: el reparto original del port.
struct Tune { int core; int prio; };
static std::mutex g_live_mutex;
static std::map<std::string, Tune> g_live;
static bool g_ignore_file = false;
static std::string g_tune_state = "archivo";

// Optimizaciones conmutables en vivo desde la telemetria ("opt part=0|1", "opt neon=0|1"...). Bits de arc_hot_flags:
// 1 part = particulas y 2 neon = matrices y vertices (arc_hot.c); 4 render = caches de Render; 8 cola = cola de copia con un
// aviso por sueno (gxm_dk.cpp) y sin releer el .ini de controles (input_map.cpp); 16 audio = audio rapido (hle_ngs.cpp);
// 32 nocomp = sin el compresor que el port pone cuando el juego no da parametros (hle_ngs.cpp); 64 cine = video HD con el
// HBINK exacto de BinkOpen (hle_io.cpp); 128 ritmo = limite de 60 que recupera retrasos y vale sin VSync (hle_sys.cpp).
static const struct { const char *name; uint32_t bit; } kHotOpts[] = {{"part", 1u}, {"neon", 2u}, {"render", 4u}, {"cola", 8u}, {"audio", 16u}, {"nocomp", 32u}, {"cine", 64u}, {"ritmo", 128u}};
// "opt nombre=0|1 [nombre=0|1 ...]" ("todo" cambia las tres). Devuelve false, sin cambiar nada, si algo no se entiende.
static bool hot_opt(const std::string &args) {
    uint32_t f = arc_hot_flags;
    size_t i = 0;
    bool any = false;
    while (i < args.size()) {
        if (args[i] == ' ') { i++; continue; }
        size_t j = args.find(' ', i);
        if (j == std::string::npos) j = args.size();
        const std::string w = args.substr(i, j - i);
        i = j;
        if (w.size() < 3 || w[w.size() - 2] != '=' || (w.back() != '0' && w.back() != '1')) return false;
        const std::string name = w.substr(0, w.size() - 2);
        uint32_t bits = name == "todo" ? 27u : 0u;
        for (const auto &o : kHotOpts) if (name == o.name) bits = o.bit;
        if (!bits) return false;
        f = w.back() == '1' ? f | bits : f & ~bits;
        any = true;
    }
    if (!any) return false;
    arc_hot_flags = f;
    return true;
}
static const std::map<std::string, Tune> &tuning() {
    static std::map<std::string, Tune> m;
    static bool loaded = false;
    if (loaded) return m;
    loaded = true;
    if (std::FILE *f = std::fopen((nxp::root_dir() + "/data/tuning.txt").c_str(), "r")) {
        char line[160];
        while (std::fgets(line, sizeof line, f)) {
            if (line[0] == '#') continue;
            for (char *c = line; *c; c++) if (*c == '\r' || *c == '\n') *c = 0;
            char *eq = std::strchr(line, '=');
            if (!eq) continue;
            *eq = 0;
            Tune tn{(int)std::strtol(eq + 1, nullptr, 0), -1};
            if (char *comma = std::strchr(eq + 1, ',')) tn.prio = (int)std::strtol(comma + 1, nullptr, 0);
            if (tn.core >= 0 && tn.core <= 3) m[line] = tn;
        }
        std::fclose(f);
        for (const auto &kv : m) vt::logf("tuning: %s -> nucleo %d prioridad %d", kv.first.c_str(), kv.second.core, kv.second.prio);
    }
    return m;
}
void apply_thread_profile(Handle me, const std::string &name, s32 base_prio) {
    // O libnx cria toda thread no núcleo padrão, e o Horizon não reveza threads de mesma prioridade: uma que não
    // dorme toma o núcleo. Cada thread nova ganha um núcleo ideal (0..2, em rodízio) e pode migrar entre os três.
    //
    // O caminho crítico do quadro são três threads: "main" (lógica do jogo), "Render" (thread do jogo que faz todos os
    // sceGxm*: monta os desenhos) e "gravacao vk" (grava os comandos Vulkan). Cada uma ganha um núcleo só seu
    // (0, 1 e 2) e prioridade acima das outras, que ficam livres nos três núcleos (ideal 2) e só rodam onde uma
    // delas estiver esperando: uma thread qualquer nunca atrasa as três. VITART_NX_PIN=0 volta ao rodízio antigo.
    static const bool pin = !(getenv("VITART_NX_PIN") && *getenv("VITART_NX_PIN") == '0');
    s32 prio = base_prio; // reaproveitada: volta à prioridade de quando foi criada
    if (!pin) svcSetThreadCoreMask(me, (s32)(g_next_core++ % 3), 0x7);
    else if (name == "main") svcSetThreadCoreMask(me, 0, 0x1), prio = 0x2A;
    else if (name == "Render") svcSetThreadCoreMask(me, 1, 0x2), prio = 0x2A;
    else if (name == "gravacao vk" || name == "copia dk") svcSetThreadCoreMask(me, 2, 0x4), prio = 0x2B;
    // Som: dorme quase sempre e acorda a cada poucos ms com prazo curto; acima de todas para não engasgar quando a
    // gravação Vulkan (núcleo 2, 0x2B) está ocupada.
    else if (name == "audio" || name == "audio_out_thread" || name == "SndStreamThread")
        svcSetThreadCoreMask(me, 2, 0x7), prio = 0x28;
    // Particulas en el nucleo 2 por delante de "copia dk" (0x2B): +6 % FPS medido. data/tuning.txt puede cambiarlo.
    else if (name == "Particle Thread") svcSetThreadCoreMask(me, 2, 0x4), prio = 0x2A;
    else svcSetThreadCoreMask(me, 2, 0x7);
    {
        const std::lock_guard<std::mutex> lk(g_live_mutex);
        const auto &tm = tuning();
        auto it = g_live.find(name);
        const bool in_live = it != g_live.end();
        if (!in_live && !g_ignore_file) it = const_cast<std::map<std::string, Tune> &>(tm).find(name);
        if ((in_live || !g_ignore_file) && it != (in_live ? g_live.end() : const_cast<std::map<std::string, Tune> &>(tm).end())) {
            const Result rcm = svcSetThreadCoreMask(me, it->second.core, 1u << it->second.core); // nucleo 3: so com forwarder de 4 nucleos
            if (R_FAILED(rcm)) vt::logf("tuning: %s -> nucleo %d recusado (rc 0x%x)", name.c_str(), it->second.core, (unsigned)rcm);
            else vt::logf("tuning: %s -> nucleo %d aceito", name.c_str(), it->second.core);
            if (it->second.prio >= 0) prio = it->second.prio;
        }
    }
    svcSetThreadPriority(me, prio);
}
} // namespace

namespace vt {
void spawn_detached(std::function<void()> fn, const char *name) {
    {
        const std::lock_guard<std::mutex> l(g_pool_mutex);
        if (!g_parked.empty()) { // há uma thread parada: ela pega a tarefa, sem criar outra
            Parked *p = g_parked.back();
            g_parked.pop_back();
            p->fn = std::move(fn), p->name = name ? name : "?", p->has = true;
            p->cv.notify_one();
            return;
        }
    }
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, 4u << 20); // o C recompilado empilha os quadros do guest no host
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    auto *s = new ThreadStart{std::move(fn), name ? name : "?"};
    pthread_t th;
    const int r = pthread_create(&th, &attr, thread_entry, s);
    pthread_attr_destroy(&attr);
    if (r != 0) {
        delete s;
        fatal("pthread_create falhou (%d) para %s", r, name ? name : "?");
    }
}
} // namespace vt

namespace nxp {
void register_main_thread() { register_current("principal"); }

// Perfil das threads "main" e "Render" do jogo: a cada 4 ms pausa cada uma, lê PC e LR, solta. Quando o PC está numa
// espera (svcWaitProcessWideKeyAtomic/svcArbitrateLock/svcWaitSynchronization), varre a pilha e guarda os 6 primeiros
// endereços de código achados: diz quem espera. A cada 10 s o log recebe os 12 PCs mais vistos de cada uma e o arquivo
// logs/perfil_<jogo>.txt é reescrito com tudo (acumulado), em offsets de main (somar ao main do .elf).
void prof_start() {
    static bool started = false;
    if (started || (getenv("VITART_NX_PROF") && *getenv("VITART_NX_PROF") == '0')) return;
    started = true;
    vt::spawn_detached([] {
        struct Target {
            const char *name;
            Handle h = 0;
            std::unordered_map<int64_t, uint32_t> pcs, lrs, win;
            std::unordered_map<std::string, uint32_t> waits;
            uint64_t total = 0, wtotal = 0;
        };
        Target tg[3]; // + a thread de gravação Vulkan (o custo de CPU por desenho fica nela)
        tg[0].name = "main", tg[1].name = "Render", tg[2].name = "gravacao vk";
        const uint64_t m = (uint64_t)(uintptr_t)&main;
        MemoryInfo cm{};
        u32 pi = 0;
        svcQueryMemory(&cm, &pi, m);
        const uint64_t clo = cm.addr, chi = cm.addr + cm.size;
        const uint64_t w1 = (uint64_t)(uintptr_t)&svcWaitProcessWideKeyAtomic, w2 = (uint64_t)(uintptr_t)&svcArbitrateLock,
                       w3 = (uint64_t)(uintptr_t)&svcWaitSynchronization;
        uint64_t last = armGetSystemTick();
        for (;;) {
            svcSleepThread(4000000ll);
            for (Target &t : tg) {
                if (!t.h) {
                    const std::lock_guard<std::mutex> lock(g_known_mutex);
                    for (const KnownThread &k : g_known)
                        if (k.name == t.name) t.h = k.h;
                    if (!t.h) continue;
                }
                if (R_FAILED(svcSetThreadActivity(t.h, ThreadActivity_Paused))) continue;
                ThreadContext c{};
                const Result rc = svcGetThreadContext3(&c, t.h);
                char key[160];
                key[0] = 0;
                if (R_SUCCEEDED(rc) && ((c.pc.x >= w1 - 4 && c.pc.x < w1 + 0x40) || (c.pc.x >= w2 - 4 && c.pc.x < w2 + 0x40) ||
                    (c.pc.x >= w3 - 4 && c.pc.x < w3 + 0x40))) {
                    MemoryInfo si{};
                    svcQueryMemory(&si, &pi, c.sp);
                    const uint64_t send = std::min<uint64_t>(si.addr + si.size, c.sp + 0x2000);
                    int found = 0, k = 0;
                    for (uint64_t a = c.sp & ~7ull; a + 8 <= send && found < 6; a += 8) {
                        const uint64_t v = *reinterpret_cast<const uint64_t *>(a);
                        if (v >= clo && v < chi) k += std::snprintf(key + k, sizeof key - k, " %llx", (unsigned long long)(v - m)), found++;
                    }
                }
                svcSetThreadActivity(t.h, ThreadActivity_Runnable);
                if (R_FAILED(rc)) continue;
                const int64_t pc = (int64_t)(c.pc.x - m), lr = (int64_t)(c.lr - m);
                t.pcs[pc]++, t.lrs[lr]++, t.win[pc]++, t.total++, t.wtotal++;
                if (key[0]) t.waits[key]++;
            }
            const uint64_t now = armGetSystemTick();
            if (armTicksToNs(now - last) < 10000000000ull) continue;
            last = now;
            for (Target &t : tg) {
                if (!t.wtotal) continue;
                std::vector<std::pair<uint32_t, int64_t>> v;
                for (auto &kv : t.win) v.push_back({kv.second, kv.first});
                std::sort(v.begin(), v.end(), [](auto &a, auto &b) { return a.first > b.first; });
                char line[900];
                int n = std::snprintf(line, sizeof line, "perfil %s: %llu amostras;", t.name, (unsigned long long)t.wtotal);
                for (size_t i = 0; i < v.size() && i < 12 && n < (int)sizeof line - 40; i++)
                    n += std::snprintf(line + n, sizeof line - n, " %llx %.1f%%", (unsigned long long)v[i].second, 100.0 * v[i].first / t.wtotal);
                vt::logf("%s", line);
                t.win.clear(), t.wtotal = 0;
            }
            char path[256];
            std::snprintf(path, sizeof path, "%s/logs/perfil_%s.txt", g_root.c_str(), GOW_GAME);
            if (FILE *f = std::fopen(path, "w")) {
                for (Target &t : tg) {
                    std::fprintf(f, "# thread %s: amostras %llu (offsets de main)\n", t.name, (unsigned long long)t.total);
                    for (int pass = 0; pass < 2; pass++) {
                        auto &src = pass ? t.lrs : t.pcs;
                        std::vector<std::pair<uint32_t, int64_t>> all;
                        for (auto &kv : src) all.push_back({kv.second, kv.first});
                        std::sort(all.begin(), all.end(), [](auto &a, auto &b) { return a.first > b.first; });
                        std::fprintf(f, "%s %s\n", pass ? "lr" : "pc", t.name);
                        for (auto &e : all) std::fprintf(f, "%llx %u\n", (unsigned long long)e.second, e.first);
                    }
                    std::vector<std::pair<uint32_t, std::string>> ws;
                    for (auto &kv : t.waits) ws.push_back({kv.second, kv.first});
                    std::sort(ws.begin(), ws.end(), [](auto &a, auto &b) { return a.first > b.first; });
                    std::fprintf(f, "espera %s\n", t.name);
                    for (size_t i = 0; i < ws.size() && i < 60; i++) std::fprintf(f, "%u:%s\n", ws[i].first, ws[i].second.c_str());
                }
                std::fclose(f);
            }
        }
    }, "perfil");
}
// Pausa cada thread conhecida e registra PC, LR e a cadeia de quadros (fp) como offsets de main (achar no gow1.map).
#ifdef GOW_PGO_GEN
extern "C" void __gcov_dump(void);
extern "C" void __gcov_reset(void);
#endif
bool live_tune(const char *cmd) {
#ifdef GOW_PGO_GEN
    if (std::strncmp(cmd, "gcov", 4) == 0) { // grava o perfil acumulado no SD
        vt::logf("pgo: gravando perfil"); __gcov_dump(); __gcov_reset(); vt::logf("pgo: perfil gravado");
        { const std::lock_guard<std::mutex> lk(g_live_mutex); g_tune_state = "gcov ok"; }
        return true;
    }
#endif
    // "set nombre=nucleo[,prio]" | "clear" (vuelve al reparto original del port, ignorando tuning.txt) | "file" (vuelve a tuning.txt)
    std::string s(cmd);
    while (!s.empty() && (s.back() == '\r' || s.back() == '\n' || s.back() == ' ')) s.pop_back();
    // "gpu aa=0 up=0 sharp=0 aniso=1 tile=64 diag=0": ajustes graficos en vivo, solo para medir (no se guardan)
    if (s == "draws") { gvk::dk::dump_draws(); return true; } // registra los dibujos de un fotograma
    if (s.rfind("hide", 0) == 0) { // "hide 10 14" oculta esos dibujos de cada fotograma; "hide" los devuelve
        int a = -1, b = -1;
        const int n = std::sscanf(s.c_str() + 4, "%d %d", &a, &b);
        gvk::dk::hide_draws(a, n == 2 ? b : a);
        vt::logf("hide %d..%d", a, n == 2 ? b : a);
        return true;
    }
    if (s.rfind("gpu ", 0) == 0) {
        const char *p = s.c_str() + 4;
        char k[8];
        unsigned v;
        int n = 0;
        while (std::sscanf(p, " %7[a-z]=%u%n", k, &v, &n) == 2) {
            const std::string key = k;
            if (key == "aa") gvk::set_gfx(0, v);
            else if (key == "up") gvk::set_gfx(1, v);
            else if (key == "sharp") gvk::set_gfx(2, v);
            else if (key == "aniso") gvk::set_gfx(3, v);
            else if (key == "tile") gvk::dk::set_tile(v);
            else if (key == "diag") gvk::set_gpu_diag(v != 0);
            else return false;
            p += n;
        }
        vt::logf("gpu: aa=%u up=%u sharp=%u aniso=%u gamma=%u sat=%u vib=%u dither=%u tile=%u", gvk::gfx(0), gvk::gfx(1), gvk::gfx(2),
                 gvk::gfx(3), gvk::gfx(4), gvk::gfx(5), gvk::gfx(6), gvk::gfx(7), gvk::dk::tile());
        return true;
    }
    if (s.rfind("opt ", 0) == 0) {
        if (!hot_opt(s.substr(4))) return false;
        vt::logf("optimizaciones: %s -> %s", s.c_str(), tune_state());
        return true;
    }
    {
        const std::lock_guard<std::mutex> lk(g_live_mutex);
        if (s.rfind("set ", 0) == 0) {
            const size_t eq = s.find('=', 4);
            if (eq == std::string::npos) return false;
            const std::string name = s.substr(4, eq - 4);
            Tune tn{(int)std::strtol(s.c_str() + eq + 1, nullptr, 0), -1};
            const size_t comma = s.find(',', eq);
            if (comma != std::string::npos) tn.prio = (int)std::strtol(s.c_str() + comma + 1, nullptr, 0);
            if (tn.core < 0 || tn.core > 3) return false;
            g_live[name] = tn;
        } else if (s == "clear") { g_live.clear(); g_ignore_file = true; }
        else if (s == "file") { g_live.clear(); g_ignore_file = false; }
        else return false;
        g_tune_state = s;
    }
    std::vector<KnownThread> ks;
    { const std::lock_guard<std::mutex> lock(g_known_mutex); ks = g_known; }
    for (const KnownThread &k : ks) apply_thread_profile(k.h, k.name, k.base_prio);
    vt::logf("tuning en vivo: %s", s.c_str());
    return true;
}
static std::atomic<unsigned> g_marks{0};
static std::mutex g_reads_m;
static long long g_reads[8];
static int g_reads_n = 0;
void note_read(long long off) {
    const std::lock_guard<std::mutex> lk(g_reads_m);
    if (g_reads_n < 8) g_reads[g_reads_n++] = off;
    else g_reads[7] = off;
}
// Captura de la pantalla en el momento de la marca: la hace y la comprime el sistema (caps:sc). logs/captura_<hora>_<marca>.jpg
static std::mutex g_shot_m;
static std::string g_shot_name;
static std::vector<unsigned char> g_shot_jpg;
bool take_shot(std::string &name, std::vector<unsigned char> &jpg) {
    const std::lock_guard<std::mutex> lk(g_shot_m);
    if (g_shot_jpg.empty()) return false;
    name.swap(g_shot_name), jpg.swap(g_shot_jpg);
    g_shot_jpg.clear();
    return true;
}
static void mark_shot(unsigned n, int fps) {
    static std::atomic<bool> busy{false};
    if (busy.exchange(true)) return;
    const uint64_t t0 = armGetSystemTick();
    Result rc = capsscInitialize();
    if (R_SUCCEEDED(rc)) {
        std::vector<uint8_t> jpg(0x80000);
        u64 size = 0;
        rc = capsscCaptureJpegScreenShot(&size, jpg.data(), jpg.size(), ViLayerStack_Screenshot, 1000000000);
        capsscExit();
        if (R_SUCCEEDED(rc) && size && size <= jpg.size()) {
            const std::time_t now = std::time(nullptr);
            std::tm tm{};
            localtime_r(&now, &tm);
            char p[96];
            std::snprintf(p, sizeof p, "/logs/captura_%02d%02d_%02d%02d%02d_%s%03u.jpg", tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec,
                          fps ? "fps" : "", fps ? (unsigned)fps : n);
            if (std::FILE *f = std::fopen((root_dir() + p).c_str(), "wb")) std::fwrite(jpg.data(), 1, size, f), std::fclose(f);
            {
                const std::lock_guard<std::mutex> lk(g_shot_m);
                g_shot_name = p + 6, g_shot_jpg.assign(jpg.begin(), jpg.begin() + size);
            }
            vt::logf("%s %u: captura %s, %llu KB, %.0f ms", fps ? "bajon" : "marca", fps ? (unsigned)fps : n, p, (unsigned long long)size / 1024, armTicksToNs(armGetSystemTick() - t0) / 1e6);
        }
    }
    if (R_FAILED(rc)) vt::logf("marca %u: sin captura (0x%x)", n, (unsigned)rc);
    busy = false;
}
void auto_shot(double fps) { vt::spawn_detached([fps] { mark_shot(0, std::max(1, (int)fps)); }, "captura"); }
void note_mark() {
    const unsigned n = ++g_marks;
    vt::logf("marca %u", n);
    vt::spawn_detached([n] { mark_shot(n, 0); }, "captura");
}
unsigned mark_count() { return g_marks.load(); }
int recent_reads(long long *out, int max) {
    const std::lock_guard<std::mutex> lk(g_reads_m);
    const int n = g_reads_n < max ? g_reads_n : max;
    for (int i = 0; i < n; i++) out[i] = g_reads[i];
    g_reads_n = 0;
    return n;
}
const char *tune_state() {
    static char buf[96];
    const std::lock_guard<std::mutex> lk(g_live_mutex);
    const uint32_t f = arc_hot_flags;
    std::snprintf(buf, sizeof buf, "part=%u neon=%u render=%u cola=%u audio=%u nocomp=%u cine=%u ritmo=%u; %.20s", f & 1u, (f >> 1) & 1u, (f >> 2) & 1u, (f >> 3) & 1u, (f >> 4) & 1u, (f >> 5) & 1u, (f >> 6) & 1u, (f >> 7) & 1u, g_tune_state.c_str());
    return buf;
}
unsigned telemetry_threads(unsigned *handles, char names[][24], unsigned max) {
    const std::lock_guard<std::mutex> lock(g_known_mutex);
    unsigned n = 0;
    for (const KnownThread &k : g_known) {
        if (n >= max) break;
        handles[n] = k.h;
        std::snprintf(names[n], 24, "%s", k.name.c_str());
        n++;
    }
    return n;
}
void dump_threads() {
    const std::lock_guard<std::mutex> lock(g_known_mutex);
    const Handle self = threadGetCurHandle();
    const uint64_t m = (uint64_t)(uintptr_t)&main;
    for (const KnownThread &t : g_known) {
        if (t.h == self) continue;
        if (R_FAILED(svcSetThreadActivity(t.h, ThreadActivity_Paused))) continue;
        ThreadContext c{};
        const Result rc = svcGetThreadContext3(&c, t.h);
        char line[640];
        int n = 0;
        if (R_SUCCEEDED(rc)) {
            n = std::snprintf(line, sizeof line, "pilha %s: pc main%+lld lr main%+lld", t.name.c_str(), (long long)(c.pc.x - m),
                              (long long)(c.lr - m));
            uint64_t fp = c.fp;
            const uint64_t sp = c.sp;
            for (int i = 0; i < 16 && fp > sp && fp < sp + (8u << 20) && !(fp & 7) && n < (int)sizeof line - 32; i++) {
                const uint64_t *f = reinterpret_cast<const uint64_t *>(fp);
                const uint64_t ret = f[1], next = f[0];
                n += std::snprintf(line + n, sizeof line - n, " <- main%+lld", (long long)(ret - m));
                if (next <= fp) break;
                fp = next;
            }
        } else {
            std::snprintf(line, sizeof line, "pilha %s: contexto indisponível (0x%x)", t.name.c_str(), rc);
        }
        // Varredura da pilha: palavras que caem no código do NRO (endereços de retorno prováveis), mesmo sem fp.
        char scan[900];
        int k = 0;
        if (R_SUCCEEDED(rc)) {
            MemoryInfo mi{};
            u32 pi = 0;
            svcQueryMemory(&mi, &pi, m);
            const uint64_t lo = mi.addr, hi = mi.addr + mi.size;
            MemoryInfo si{};
            svcQueryMemory(&si, &pi, c.sp);
            const uint64_t send = std::min<uint64_t>(si.addr + si.size, c.sp + 0x4000);
            int found = 0;
            for (uint64_t a = c.sp & ~7ull; a + 8 <= send && found < 40 && k < (int)sizeof scan - 24; a += 8) {
                const uint64_t v = *reinterpret_cast<const uint64_t *>(a);
                if (v >= lo && v < hi) k += std::snprintf(scan + k, sizeof scan - k, " %llx", (unsigned long long)(v - m)), found++;
            }
        }
        svcSetThreadActivity(t.h, ThreadActivity_Runnable);
        vt::logf("%s", line);
        if (k) vt::logf("  varredura %s (main+hex):%s", t.name.c_str(), scan);
    }
}
} // namespace nxp

// ------------------------------------------------------------------- operações no SD
// Cada abertura/criação/consulta no sistema de arquivos passa por aqui (-Wl,--wrap): o vigia mostra as que estão
// pendentes (caminho, thread, há quanto tempo) e as últimas concluídas; as que passam de 200 ms vão para o log.
namespace {
struct FsOp {
    std::atomic<uint64_t> t0{0}; // 0 = livre
    Handle h = 0;
    const char *op = "";
    char path[192] = {};
};
FsOp g_fsops[32];
std::mutex g_fs_recent_mutex;
std::string g_fs_recent[8];
unsigned g_fs_recent_n = 0;
thread_local bool g_in_fs_log = false;

std::string thread_name(Handle h) {
    const std::lock_guard<std::mutex> lock(g_known_mutex);
    for (const KnownThread &t : g_known)
        if (t.h == h) return t.name;
    char b[24];
    std::snprintf(b, sizeof b, "thread 0x%x", h);
    return b;
}

struct FsScope {
    FsOp *slot = nullptr;
    const char *op;
    const char *path;
    uint64_t t0 = armGetSystemTick();
    Result r = 0;
    FsScope(const char *o, const char *p) : op(o), path(p ? p : "") {
        for (FsOp &s : g_fsops) {
            uint64_t z = 0;
            if (s.t0.compare_exchange_strong(z, t0)) {
                s.h = threadGetCurHandle();
                s.op = op;
                std::snprintf(s.path, sizeof s.path, "%s", path);
                slot = &s;
                break;
            }
        }
    }
    ~FsScope() {
        if (slot) slot->t0.store(0);
        const double ms = armTicksToNs(armGetSystemTick() - t0) / 1e6;
        char b[260];
        std::snprintf(b, sizeof b, "%s %s -> 0x%x (%.1f ms)", op, path, r, ms);
        {
            const std::lock_guard<std::mutex> lock(g_fs_recent_mutex);
            g_fs_recent[g_fs_recent_n++ % 8] = b;
        }
        if (ms > 200 && !g_in_fs_log) {
            g_in_fs_log = true;
            vt::logf("sd lento: %s", b);
            g_in_fs_log = false;
        }
    }
};
} // namespace

extern "C" {
Result __real_fsFsOpenFile(FsFileSystem *, const char *, u32, FsFile *);
Result __real_fsFsOpenDirectory(FsFileSystem *, const char *, u32, FsDir *);
Result __real_fsFsCreateFile(FsFileSystem *, const char *, s64, u32);
Result __real_fsFsCreateDirectory(FsFileSystem *, const char *);
Result __real_fsFsGetEntryType(FsFileSystem *, const char *, FsDirEntryType *);
Result __wrap_fsFsOpenFile(FsFileSystem *fs, const char *p, u32 mode, FsFile *out) {
    FsScope s("abrir", p);
    return s.r = __real_fsFsOpenFile(fs, p, mode, out);
}
Result __wrap_fsFsOpenDirectory(FsFileSystem *fs, const char *p, u32 mode, FsDir *out) {
    FsScope s("abrir pasta", p);
    return s.r = __real_fsFsOpenDirectory(fs, p, mode, out);
}
Result __wrap_fsFsCreateFile(FsFileSystem *fs, const char *p, s64 size, u32 opt) {
    FsScope s("criar", p);
    return s.r = __real_fsFsCreateFile(fs, p, size, opt);
}
Result __wrap_fsFsCreateDirectory(FsFileSystem *fs, const char *p) {
    FsScope s("criar pasta", p);
    return s.r = __real_fsFsCreateDirectory(fs, p);
}
Result __wrap_fsFsGetEntryType(FsFileSystem *fs, const char *p, FsDirEntryType *out) {
    FsScope s("tipo", p);
    return s.r = __real_fsFsGetEntryType(fs, p, out);
}
}

namespace nxp {
void dump_fs_ops(bool recent) {
    const uint64_t now = armGetSystemTick();
    for (FsOp &s : g_fsops) {
        const uint64_t t0 = s.t0.load();
        if (!t0) continue;
        vt::logf("sd pendente: %s %s por %s há %.1f s", s.op, s.path, thread_name(s.h).c_str(),
                 armTicksToNs(now - t0) / 1e9);
    }
    if (!recent) return;
    const std::lock_guard<std::mutex> lock(g_fs_recent_mutex);
    for (unsigned i = 0; i < 8 && i < g_fs_recent_n; i++)
        vt::logf("sd recente: %s", g_fs_recent[(g_fs_recent_n - 1 - i) % 8].c_str());
}
} // namespace nxp

// ------------------------------------------------------------------------- falhas
// Tratador de exceções do libnx: grava logs/crash.txt com o PC (e o PC relativo a main, para achar no gow1.map), o
// endereço da falha e, se ele cair na janela do guest, o endereço do Vita correspondente.
extern "C" {
alignas(16) u8 __nx_exception_stack[0x8000];
u64 __nx_exception_stack_size = sizeof(__nx_exception_stack);
extern "C" int main(int, char **);
void __libnx_exception_handler(ThreadExceptionDump *ctx) {
    char path[256];
    std::snprintf(path, sizeof path, "%s/logs/crash.txt", nxp::root_dir().c_str());
    if (FILE *f = std::fopen(path, "w")) {
        const uint64_t base = (uint64_t)(uintptr_t)nxp::g_window_base();
        std::fprintf(f, "exceção 0x%x\npc  0x%016llx (main%+lld)\nlr  0x%016llx (main%+lld)\nfar 0x%016llx\n", ctx->error_desc,
                     (unsigned long long)ctx->pc.x, (long long)(ctx->pc.x - (uintptr_t)&main), (unsigned long long)ctx->lr.x,
                     (long long)(ctx->lr.x - (uintptr_t)&main), (unsigned long long)ctx->far.x);
        if (base && ctx->far.x >= base && ctx->far.x < base + 0x100000000ull)
            std::fprintf(f, "endereço do guest 0x%08llx\n", (unsigned long long)(ctx->far.x - base));
        for (int i = 0; i < 29; i++) std::fprintf(f, "x%-2d 0x%016llx\n", i, (unsigned long long)ctx->cpu_gprs[i].x);
        std::fclose(f);
    }
    svcExitProcess();
}
}
