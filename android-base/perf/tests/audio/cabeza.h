#include <vector>
#include <memory>
#include <cmath>
#include <cstring>
#include <cstdint>
#include <cstdio>
#include <algorithm>
#include <chrono>
#include <mutex>
#include <random>
static bool FAST;
#define NGS_FAST() FAST
static uint8_t MEM[1<<20]; uint32_t rd32(uint32_t p){uint32_t v;memcpy(&v,MEM+p,4);return v;} float rdf(uint32_t p){float v;memcpy(&v,MEM+p,4);return v;}
void wr(uint32_t p,uint32_t v){memcpy(MEM+p,&v,4);} void wf(uint32_t p,float v){memcpy(MEM+p,&v,4);}
static int g_granularity=512,g_rate=48000; static bool g_log=false; static uint64_t g_comp_samples,g_comp_reduced; template<class...X>void logf(X...){}
struct arc_ctx{}; float mb_gain(float x){return std::pow(10.f,x/2000.f);}
