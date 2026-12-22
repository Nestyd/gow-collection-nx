// Prueba en PC de la cola de copia (opt cola): replica la logica de cq_worker / cq_wake / cq_sync / publicar de
// gxm_dk.cpp con las mismas primitivas (std::mutex, std::condition_variable). No compila el archivo real: si cambia
// la logica alli, hay que cambiarla aqui. Comprueba que no se pierde ninguna copia en modo nuevo, antiguo y cambiando
// en vivo. NO prueba el planificador de la Switch (prioridades, un nucleo compartido): eso solo se ve en consola.
#include <atomic>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <chrono>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
using namespace std; using clk=chrono::steady_clock;
constexpr uint32_t Cap=16384; uint64_t q[Cap]; atomic<uint32_t> head{0},tail{0}; atomic<bool> slp{false},stop{false}; atomic<int> mode{1};
mutex m; condition_variable cv; uint64_t sum=0; atomic<uint64_t> timeouts{0};
void worker(){ uint32_t t=0; for(;;){ uint32_t h=head.load(memory_order_acquire);
  if(h==t){ auto u=clk::now()+chrono::microseconds(5); while((h=head.load(memory_order_acquire))==t&&clk::now()<u){}
    if(h==t&&mode.load()){ unique_lock<mutex> lk(m); for(;;){ slp.store(true); if((h=head.load())!=t)break; if(cv.wait_for(lk,chrono::milliseconds(20))==cv_status::timeout&&head.load()!=t)timeouts++; if((h=head.load())!=t)break; if(stop)return;} slp.store(false);}
    else if(h==t){ unique_lock<mutex> lk(m); slp.store(true); while((h=head.load())==t){cv.wait_for(lk,chrono::milliseconds(20)); if(stop)return;} slp.store(false);} }
  while(t!=h){ sum+=q[t%Cap]; tail.store(++t,memory_order_release); if(t==h) h=head.load(memory_order_acquire);} } }
void wake(){ if(!slp.load())return; if(mode.load()){ if(slp.exchange(false)){ {lock_guard<mutex> lk(m);} cv.notify_one(); } return;} lock_guard<mutex> lk(m); cv.notify_one(); }
void sync_(){ uint32_t h=head.load(memory_order_relaxed); if(tail.load(memory_order_acquire)==h)return; wake(); while(tail.load(memory_order_acquire)!=h){ wake(); if(mode.load()) this_thread::sleep_for(chrono::microseconds(30)); else this_thread::yield(); } }
int main(int c,char**v){ int tog=atoi(v[1]); mode=tog==2?0:1; thread w(worker); uint64_t want=0,n=0; double worst=0; auto end=clk::now()+chrono::seconds(12); unsigned r=1;
  while(clk::now()<end){ r=r*1103515245+12345; int k=1+(r>>16)%400;
    for(int i=0;i<k;i++){ uint32_t h=head.load(memory_order_relaxed); if(h-tail.load(memory_order_acquire)>=Cap) sync_(); q[h%Cap]=++n; want+=n; head.store(h+1,memory_order_release);
      if(slp.load()&&h+1-tail.load(memory_order_relaxed)>=4) wake(); if(((r>>3)&63)==0&&i%16==0) this_thread::sleep_for(chrono::microseconds(30)); }
    auto a=clk::now(); sync_(); double ms=chrono::duration<double,milli>(clk::now()-a).count(); if(ms>worst)worst=ms;
    if(sum!=want){ printf("FALLO: suma distinta\n"); _Exit(1);} if(tog==1&&(r&255)==0) mode=!mode.load();
    if((r>>8&31)==0) this_thread::sleep_for(chrono::microseconds(200)); }
  stop=true; cv.notify_all(); w.join(); printf("modo %s: %llu copias, 0 perdidas, peor sync %.1f ms, despertares por plazo %llu\n",tog==1?"cambiando en vivo":tog==2?"antiguo":"nuevo",(unsigned long long)n,worst,(unsigned long long)timeouts.load()); }
