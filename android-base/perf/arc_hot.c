/* Versiones reescritas a mano de cuatro funciones calientes de God of War (modulo gow1), con interruptor en vivo.
 *
 * Contrato: partiendo del mismo ctx y la misma memoria, dejan el mismo ctx y la misma memoria (salvo la pila por
 * debajo de SP al volver) y hacen las mismas llamadas con los mismos registros que el C generado actual
 * (ARC_LIVE_SYNC=1, ARC_DLOCAL=1). Las funciones originales siguen en el NRO, intactas (con su perfil PGO): con la
 * opcion apagada se ejecutan ellas. Este archivo se copia a GEN/gow1/ al compilar.
 *
 * arc_hot_flags (definida por el runtime, nx_platform.cpp): 1 = particulas, 2 = NEON (matrices y vertices).
 */
#include <arm_neon.h>

#include "arc.h"
#include "arc_funcs.h"

extern volatile uint32_t arc_hot_flags;

#define S32(a) ARC_LH(a)                       /* ldrsh: 16 bits con signo */
#define SREG(n) (((uint32_t *)ctx->d)[n])      /* registro s<n> */
static inline float asf(uint32_t b) { return arc_bitsf(b); }
static inline uint32_t asu(float f) { return arc_fbits(f); }
static inline uint32x4_t ld4(uint32_t a) { return vreinterpretq_u32_u8(vld1q_u8(ARC_P(a))); }
static inline float32x4_t ld4f(uint32_t a) { return vreinterpretq_f32_u8(vld1q_u8(ARC_P(a))); }
static inline void st4(uint32_t a, uint32x4_t v) { vst1q_u8(ARC_P(a), vreinterpretq_u8_u32(v)); }
static inline void st4f(uint32_t a, float32x4_t v) { vst1q_u8(ARC_P(a), vreinterpretq_u8_f32(v)); }
/* VFP escalar con las reglas de NaN de ARM, igual que el codigo generado */
static inline float vadd_s(float x, float y) { return ARC_FIX_S2(x + y, x, y); }
static inline float vsub_s(float x, float y) { return ARC_FIX_S2(x - y, x, y); }
static inline float vmul_s(float x, float y) { return ARC_FIX_S2(x * y, x, y); }
static inline float vmla_s(float acc, float x, float y) { return vadd_s(acc, vmul_s(x, y)); }

/* ======================================================================== 0x81118b58: particulas */

/* 4 pasos del generador del juego (x' = x*75 mod 65537, x en [0,1)) en paralelo. Los NaN acaban en 0 en el vcvt. */
static inline float32x4_t rng4(float32x4_t st, int32x2_t magic) {
  float32x4_t t = vaddq_f32(vdupq_n_f32(0.5f), vmulq_f32(st, vdupq_n_f32(65536.0f)));
  int32x4_t m = vmulq_s32(vcvtq_s32_f32(t), vdupq_n_s32(75));
  int32x4_t hi = vshrn_high_n_s64(vshrn_n_s64(vmull_s32(vget_low_s32(m), magic), 32), vmull_s32(vget_high_s32(m), magic), 32);
  int32x4_t q = vsubq_s32(vshrq_n_s32(hi, 15), vshrq_n_s32(m, 31));
  int32x4_t rem = vsubq_s32(m, vaddq_s32(vshlq_n_s32(q, 16), q));
  return vmulq_f32(vcvtq_f32_s32(rem), vdupq_n_f32(0x1p-16f));
}

__attribute__((noinline)) static void part_call(arc_ctx *ctx, uint32_t target, uint32_t from, uint32_t ret) {
  arc_dispatch(ctx, target, from);
  if (__builtin_expect(ctx->r[15] != ret, 0)) arc_ret_mismatch(ctx, ret);
}

static void part_native(arc_ctx *ctx) {
  const uint32_t sp0 = ctx->r[13], sp = sp0 - 0x498u;
  uint32_t r0 = ctx->r[0], r1 = ctx->r[1], r2 = ctx->r[2], r3 = ctx->r[3], r12 = ctx->r[12], lr;

  /* push {r4-r8, sb, sl, fp, lr}; vpush {d8-d11}: se guardan en la pila del guest y se releen al volver */
  ARC_SW(sp0 - 36u, ctx->r[4]); ARC_SW(sp0 - 32u, ctx->r[5]); ARC_SW(sp0 - 28u, ctx->r[6]);
  ARC_SW(sp0 - 24u, ctx->r[7]); ARC_SW(sp0 - 20u, ctx->r[8]); ARC_SW(sp0 - 16u, ctx->r[9]);
  ARC_SW(sp0 - 12u, ctx->r[10]); ARC_SW(sp0 - 8u, ctx->r[11]); ARC_SW(sp0 - 4u, ctx->r[14]);
  ARC_S64(sp0 - 68u, ctx->d[8]); ARC_S64(sp0 - 60u, ctx->d[9]);
  ARC_S64(sp0 - 52u, ctx->d[10]); ARC_S64(sp0 - 44u, ctx->d[11]);
  ARC_SW(sp + 0x450u, ARC_LW(0x80f00000u));

  const uint32_t tab = r2, out = r3, param = r0, in = r1;
  const uint32_t r5 = ARC_LW(tab + 8u);
  uint32_t s[14];
  for (int i = 0; i < 14; i++) s[i] = SREG(i);
  ARC_SW(sp + 0x428u, s[0]);                       /* argumento float dt */
  const uint32_t rng = ARC_LW(sp0);                /* estado del generador (4 floats) */
  const uint32_t arg2 = ARC_LW(sp0 + 4u);
  /* como el original, estos punteros viven en el marco (los callees y la copia final podrian pisarlos) */
  ARC_SW(sp + 0x430u, tab);
  ARC_SW(sp + 0x434u, param);
  ARC_SW(sp + 0x438u, out + (r5 & ~3u));
  ARC_SW(sp + 0x43cu, arg2);

  /* 1) posiciones iniciales: copia de 16 bytes por carril */
  for (uint32_t k = 0; k < 8; k++) {
    const uint32_t idx = S32(tab + 0x10u + 2u * k);
    if ((int32_t)idx >= 0) {
      const uint32x4_t v = ld4(in + 16u * k);
      st4(out + (idx << 4), v);
      vst1q_u32(s, v);
    }
  }
  /* 2) cuarta componente */
  for (uint32_t k = 0; k < 8; k++) {
    const uint32_t idx = S32(tab + 0x20u + 2u * k);
    if ((int32_t)idx >= 0) {
      const uint32_t v = ARC_LW(in + 16u * k + 0xcu);
      ARC_SW(out + (idx << 4) + 0xcu, v);
      s[0] = v;
    }
  }
  s[5] = 0x47800000u;   /* 65536 */
  s[6] = 0x37800000u;   /* 2^-16 */

  uint32_t fp = out + 0x10u;
  lr = 0;
  /* 3a) atributo de 4 componentes aleatorio: base + estado * rango */
  for (uint32_t k = 0; k < 8; k++) {
    lr = S32(tab + 0x30u + 2u * k);
    if ((int32_t)lr < 0) continue;
    const float32x4_t base = ld4f(fp), range = ld4f(fp + 0x10u), st = ld4f(rng);
    const uint32_t dst = out + (lr << 4);
    fp += 0x20u;
    float32x4_t res = vaddq_f32(base, vmulq_f32(st, range));
    if (__builtin_expect(vminvq_u32(vceqq_f32(res, res)) == 0, 0)) {   /* algun NaN: reglas de ARM carril a carril */
      float b[4], x[4], y[4], o[4];
      vst1q_f32(b, base); vst1q_f32(x, st); vst1q_f32(y, range);
      for (int j = 0; j < 4; j++) o[j] = vmla_s(b[j], x[j], y[j]);
      res = vld1q_f32(o);
    }
    const uint32_t magic = ARC_LW(0x81118cccu);
    const uint32x4_t nw = vreinterpretq_u32_f32(rng4(st, vdup_n_s32((int32_t)magic)));
    st4(rng, nw);
    st4f(dst, res);
    s[0] = vgetq_lane_u32(nw, 2);
    s[7] = vgetq_lane_u32(nw, 3);
    vst1q_u32(s + 1, vreinterpretq_u32_f32(res));
    s[8] = asu(vgetq_lane_f32(range, 2));
    s[9] = asu(vgetq_lane_f32(range, 3));
    vst1q_u32(s + 10, vreinterpretq_u32_f32(st));
    r1 = dst;
    lr = 0;
  }
  /* 3b) atributo de 1 componente aleatorio (w) */
  for (uint32_t k = 0; k < 8; k++) {
    const uint32_t idx = S32(tab + 0x40u + 2u * k);
    lr = fp;
    r1 = idx;
    if ((int32_t)idx < 0) continue;
    const float base = asf(ARC_LW(fp + 0xcu)), range = asf(ARC_LW(fp + 0x1cu));
    const uint32_t st2 = ARC_LW(rng + 8u), st3 = ARC_LW(rng + 0xcu), st0 = ARC_LW(rng), st1 = ARC_LW(rng + 4u);
    const uint32_t dst = out + (idx << 4);
    fp += 0x20u;
    const float w = vmla_s(base, asf(st3), range);
    const uint32_t magic = ARC_LW(0x81118e60u);
    const uint32x4_t stv = {st0, st1, st2, st3};
    const uint32x4_t nw = vreinterpretq_u32_f32(rng4(vreinterpretq_f32_u32(stv), vdup_n_s32((int32_t)magic)));
    st4(rng, nw);
    ARC_SW(dst + 0xcu, asu(w));
    s[0] = vgetq_lane_u32(nw, 2);
    s[2] = vgetq_lane_u32(nw, 3);
    s[1] = asu(w);
    s[3] = st3;
    s[4] = st0;
    s[7] = st1;
    lr = 0;
  }

  r3 = 8;
  r0 = 0;
  const float s19a = asf(ARC_LW(out + 0xcu));
  s[0] = 0;
  const uint32_t c16 = ARC_LW(out), c17 = ARC_LW(out + 4u), c18 = ARC_LW(out + 8u);
  ctx->fpscr = (ctx->fpscr & 0x0fffffffu) | arc_vcmp_flags((double)s19a, (double)0.0f);
  const uint32_t nf = ctx->fpscr >> 31, vf = (ctx->fpscr >> 28) & 1u;

  if (nf == vf) {                                  /* s19 >= 0: actualizacion por tipo de particula */
    s[0] = ARC_LW(sp + 0x428u);
    const uint32_t s20 = ARC_LW(ARC_LW(sp + 0x434u) + 0xccu);
    const uint32_t tab2 = ARC_LW(sp + 0x430u);
    const float s19 = vsub_s(asf(s[0]), s19a);
    const float s21 = vsub_s(s19, asf(s20));
    float s22 = vmul_s(s19, 0.5f);
    float s23 = vmul_s(s21, 0.5f);
    s22 = vmul_s(s22, s19);
    s23 = vmul_s(s23, s21);
    r1 = sp + 0x20u;
    for (uint32_t k = 0; k < 8; k++) {
      lr = S32(tab2 + 0x70u + 2u * k);
      if ((int32_t)lr < 0) continue;
      r2 = S32(tab2 + 0x80u + 2u * k);
      const uint32_t fn_ = ARC_LW(0x812b7760u + (lr << 2));
      s[0] = asu(s19); s[1] = asu(s22); s[2] = asu(s21); s[3] = asu(s23);
      s[4] = c16; s[5] = c17; s[6] = c18; s[7] = s20;
      ctx->r[0] = out + (r2 << 4); ctx->r[1] = r1; ctx->r[2] = r2; ctx->r[3] = fn_;
      ctx->r[12] = r12; ctx->r[13] = sp; ctx->r[14] = 0x81118eddu;
      for (int i = 0; i < 14; i++) SREG(i) = s[i];
      lr = 0x81118eddu;
      part_call(ctx, fn_, 0x81118edau, 0x81118eddu);
      r0 = ctx->r[0]; r3 = ctx->r[3]; r12 = ctx->r[12];
      for (int i = 0; i < 14; i++) s[i] = SREG(i);
      r1 = r0;                                     /* el callee devuelve el final de lo que escribio */
    }
    /* copia de los vectores calculados a sus huecos */
    const uint32_t buf = sp + 0x224u;
    r1 = sp + 0x20u;
    for (uint32_t k = 0; k < 8; k++) {
      lr = S32(tab2 + 0x50u + 2u * k);
      if ((int32_t)lr < 0) continue;
      const uint32_t dst = buf + (lr << 4);
      const uint32_t v0 = ARC_LW(r1), v1 = ARC_LW(r1 + 4u);
      ARC_SW(dst, v0);
      const uint32_t v2 = ARC_LW(r1 + 8u), v3 = ARC_LW(r1 + 0xcu);
      ARC_SW(dst + 4u, v1);
      ARC_SW(dst + 8u, v2);
      ARC_SW(dst + 0xcu, v3);
      r1 += 16u;
      s[0] = v2; s[1] = v1; s[2] = v3;
    }
    for (uint32_t k = 0; k < 8; k++) {
      r12 = S32(tab2 + 0x60u + 2u * k);
      if ((int32_t)r12 < 0) continue;
      const uint32_t v = ARC_LW(r1 + 0xcu);
      r1 += 16u;
      ARC_SW(buf + (r12 << 4) + 0xcu, v);
      s[0] = v;
    }
    const uint32_t type = ARC_LW(tab2 + 4u);
    const uint32_t fn_ = ARC_LW(0x812b77b0u + (type << 2));
    ctx->r[1] = ARC_LW(sp + 0x434u) + 0x24u; ctx->r[2] = ARC_LW(sp + 0x438u); ctx->r[0] = ARC_LW(sp + 0x43cu); ctx->r[3] = buf;
    ctx->r[12] = r12; ctx->r[13] = sp; ctx->r[14] = 0x81118f7bu;
    for (int i = 0; i < 14; i++) SREG(i) = s[i];
    part_call(ctx, fn_, 0x81118f78u, 0x81118f7bu);
    /* r2, r3, r12, lr y d0-d6 quedan como los dejo el callee */
  } else {
    ctx->r[2] = rng; ctx->r[3] = r3; ctx->r[12] = r12; ctx->r[14] = lr;
    for (int i = 0; i < 14; i++) SREG(i) = s[i];
  }

  const uint32_t guard = ARC_LW(sp + 0x450u), now = ARC_LW(0x80f00000u);
  if (__builtin_expect(guard != now, 0)) arc_trap(ctx, 0x81118f98u);   /* pila corrompida: el original aborta */
  const uint32_t diff = now - guard;
  ctx->n = diff >> 31; ctx->z = diff == 0; ctx->c = now >= guard; ctx->v = ((now ^ guard) & (now ^ diff)) >> 31;
  ctx->r[0] = now; ctx->r[1] = guard;
  ctx->d[8] = ARC_L64(sp0 - 68u); ctx->d[9] = ARC_L64(sp0 - 60u);
  ctx->d[10] = ARC_L64(sp0 - 52u); ctx->d[11] = ARC_L64(sp0 - 44u);
  ctx->r[4] = ARC_LW(sp0 - 36u); ctx->r[5] = ARC_LW(sp0 - 32u); ctx->r[6] = ARC_LW(sp0 - 28u);
  ctx->r[7] = ARC_LW(sp0 - 24u); ctx->r[8] = ARC_LW(sp0 - 20u); ctx->r[9] = ARC_LW(sp0 - 16u);
  ctx->r[10] = ARC_LW(sp0 - 12u); ctx->r[11] = ARC_LW(sp0 - 8u); ctx->r[15] = ARC_LW(sp0 - 4u);
  ctx->r[13] = sp0;
}

/* ================================================================ 0x8110e65c: matriz 4x4 = B * A */

/* Cuerpo rapido: solo si todas las entradas son 0 o tienen magnitud en [2^-50, 2^60). Entonces ningun producto ni
 * suma puede dar NaN, infinito o denormal (todo valor es multiplo de 2^-123 como poco) y vmul/vadd de NEON de ARMv7
 * (flush-to-zero, NaN por defecto) coinciden bit a bit con FMUL/FADD. Si no, se ejecuta la funcion original. */
static inline uint32x4_t mat_bad(uint32x4_t v) {
  const uint32x4_t a = vandq_u32(v, vdupq_n_u32(0x7fffffffu));
  const uint32x4_t lo = vdupq_n_u32((127u - 50u) << 23), span = vdupq_n_u32(110u << 23);
  return vbicq_u32(vcgeq_u32(vsubq_u32(a, lo), span), vceqzq_u32(a));
}

static inline float32x4_t mat_col(const float32x4_t b[4], float32x4_t a) {
  float32x4_t r = vmulq_laneq_f32(b[0], a, 0);
  r = vaddq_f32(r, vmulq_laneq_f32(b[1], a, 1));
  r = vaddq_f32(r, vmulq_laneq_f32(b[2], a, 2));
  return vaddq_f32(r, vmulq_laneq_f32(b[3], a, 3));
}

static void mat_native(arc_ctx *ctx) {
  const uint32_t dst = ctx->r[0], pa = ctx->r[1], pb = ctx->r[2], sp0 = ctx->r[13];
  const uint32_t guard = ARC_LW(0x80f00000u);
  uint32x4_t ua[4], ub[4], bad = vdupq_n_u32(0);
  for (int i = 0; i < 4; i++) {
    ua[i] = ld4(pa + 16u * i);
    ub[i] = ld4(pb + 16u * i);
    bad = vorrq_u32(bad, vorrq_u32(mat_bad(ua[i]), mat_bad(ub[i])));
  }
  /* la salida no puede pisar el canario ni el marco de la funcion */
  if (__builtin_expect(vmaxvq_u32(bad) != 0 || dst - (0x80f00000u - 63u) < 67u || dst - (sp0 - 0x90u - 63u) < 0x90u + 63u, 0)) {
    arc_8110e65ct_sub_8110e65c_t(ctx);
    return;
  }
  float32x4_t b[4];
  for (int i = 0; i < 4; i++) b[i] = vreinterpretq_f32_u32(ub[i]);
  const uint32x4_t o0 = vreinterpretq_u32_f32(mat_col(b, vreinterpretq_f32_u32(ua[0])));
  const uint32x4_t o1 = vreinterpretq_u32_f32(mat_col(b, vreinterpretq_f32_u32(ua[1])));
  const uint32x4_t o2 = vreinterpretq_u32_f32(mat_col(b, vreinterpretq_f32_u32(ua[2])));
  const uint32x4_t o3 = vreinterpretq_u32_f32(mat_col(b, vreinterpretq_f32_u32(ua[3])));
  st4(dst, o0); st4(dst + 16u, o1); st4(dst + 32u, o2); st4(dst + 48u, o3);

  vst1q_u8((uint8_t *)&ctx->d[0], vreinterpretq_u8_u32(ua[0]));
  vst1q_u8((uint8_t *)&ctx->d[2], vreinterpretq_u8_u32(ua[1]));
  vst1q_u8((uint8_t *)&ctx->d[4], vreinterpretq_u8_u32(o3));
  vst1q_u8((uint8_t *)&ctx->d[6], vreinterpretq_u8_u32(ua[2]));
  vst1q_u8((uint8_t *)&ctx->d[16], vreinterpretq_u8_u32(o0));
  vst1q_u8((uint8_t *)&ctx->d[18], vreinterpretq_u8_u32(o1));
  vst1q_u8((uint8_t *)&ctx->d[20], vreinterpretq_u8_u32(o2));
  ctx->r[0] = guard; ctx->r[1] = guard; ctx->r[2] = vgetq_lane_u32(o3, 3); ctx->r[3] = vgetq_lane_u32(o0, 1);
  ctx->r[15] = ctx->r[14];
  ctx->n = 0; ctx->z = 1; ctx->c = 1; ctx->v = 0;
}

/* ============================================== 0x810b31ce: vertices comprimidos a float + indices de tira */

static void vtx_native(arc_ctx *ctx) {
  const uint32_t sp0 = ctx->r[13], sp = sp0 - 0x78u, fp = (sp + 8u) & ~15u;
  const uint32_t a_r1 = ctx->r[1], a_r2 = ctx->r[2];
  uint32_t r3 = ctx->r[3];
  ARC_SW(sp0 - 32u, ctx->r[4]); ARC_SW(sp0 - 28u, ctx->r[5]); ARC_SW(sp0 - 24u, ctx->r[6]); ARC_SW(sp0 - 20u, ctx->r[7]);
  ARC_SW(sp0 - 16u, ctx->r[8]); ARC_SW(sp0 - 12u, ctx->r[9]); ARC_SW(sp0 - 8u, ctx->r[11]); ARC_SW(sp0 - 4u, ctx->r[14]);
  ARC_SW(fp + 0x4cu, ARC_LW(0x80f00000u));
  const uint32_t obj = ARC_LW(ctx->r[0] + 0xccu);
  uint32_t r7 = ARC_LW(sp0), r6 = ARC_LW(sp0 + 4u);
  uint32_t idx = ARC_LW(obj), nidx = ARC_LW(obj + 4u), nvtx = ARC_LW(obj + 8u);
  uint32_t ip = ARC_LW(obj + 0xcu), r5 = ARC_LW(obj + 0x10u);
  /* valores por defecto para los atributos que faltan (en la pila del guest, se leen por puntero) */
  ARC_SW(fp, 0); ARC_SW(fp + 4u, 0x80u); ARC_SW(fp + 8u, 0); ARC_SW(fp + 0xcu, 0);
  for (uint32_t i = 0; i < 4; i++) ARC_SW(fp + 0x10u + 4u * i, 0x80u);
  for (uint32_t i = 0; i < 4; i++) ARC_SW(fp + 0x20u + 4u * i, 0);
  uint32_t st3 = 16, st7 = 16, st6 = 16;
  if (r3 == 0) r3 = fp, st3 = 0;
  if (r7 == 0) r7 = fp + 0x10u, st7 = 0;
  if (r6 == 0) r6 = fp + 0x20u, st6 = 0;

  const int32_t count = (int32_t)a_r1;
  uint32_t src = a_r2;
  if (count > 0) {
    float32x4_t n0 = vdupq_n_f32(0), n1 = n0, q2 = n0, q3 = n0;
    float32x2_t d18 = vdup_n_f32(0), d19 = d18;
    for (int32_t i = 0; i < count; i++) {
      const float32x4_t q0 = vcvtq_f32_s32(vreinterpretq_s32_u32(ld4(r3)));
      const float32x4_t q1 = vcvtq_n_f32_s32(vreinterpretq_s32_u32(ld4(r7)), 7);
      q2 = vcvtq_n_f32_s32(vreinterpretq_s32_u32(ld4(r6)), 12);
      q3 = vcvtq_n_f32_s32(vreinterpretq_s32_u32(ld4(src - 4u)), 4);
      const uint32_t prev = idx, flag = ARC_LW(src + 0xcu);
      d18 = vext_f32(vget_low_f32(q0), vget_high_f32(q0), 1);
      d19 = vget_low_f32(q1);
      n0 = vextq_f32(q3, q0, 1);
      n1 = vcombine_f32(vget_high_f32(q1), vget_low_f32(q2));
      src += 16u;
      st4f(ip, n0);
      st4f(ip + 16u, vcombine_f32(d18, d19));
      nvtx++;
      st4f(ip + 32u, n1);
      r3 += st3; r7 += st7; r6 += st6;
      ip += 48u;
      idx = prev + 1u;
      if (flag != 0x8000u && (int32_t)idx > 2) {
        ARC_SW(r5 + 8u, prev);
        ARC_SW(r5, prev - 2u);
        ARC_SW(r5 + 4u, prev - 1u);
        r5 += 12u;
        nidx += 3u;
      }
    }
    vst1q_f32((float *)&ctx->d[0], n0);
    vst1q_f32((float *)&ctx->d[2], n1);
    vst1q_f32((float *)&ctx->d[4], q2);
    vst1q_f32((float *)&ctx->d[6], q3);
    vst1_f32((float *)&ctx->d[18], d18);
    vst1_f32((float *)&ctx->d[19], d19);
  }
  ARC_SW(obj, idx); ARC_SW(obj + 4u, nidx); ARC_SW(obj + 8u, nvtx); ARC_SW(obj + 0xcu, ip); ARC_SW(obj + 0x10u, r5);
  const uint32_t guard = ARC_LW(fp + 0x4cu), now = ARC_LW(0x80f00000u);
  if (__builtin_expect(guard != now, 0)) arc_trap(ctx, 0x810b3358u);
  ctx->n = 0; ctx->z = 1; ctx->c = 1; ctx->v = 0;
  ctx->r[0] = now; ctx->r[1] = guard; ctx->r[2] = nidx; ctx->r[3] = nvtx; ctx->r[12] = ip;
  ctx->r[4] = ARC_LW(sp0 - 32u); ctx->r[5] = ARC_LW(sp0 - 28u); ctx->r[6] = ARC_LW(sp0 - 24u); ctx->r[7] = ARC_LW(sp0 - 20u);
  ctx->r[8] = ARC_LW(sp0 - 16u); ctx->r[9] = ARC_LW(sp0 - 12u); ctx->r[11] = ARC_LW(sp0 - 8u); ctx->r[15] = ARC_LW(sp0 - 4u);
}

/* ============================================== 0x810b354e: v * escala + desplazamiento + indices de tira */

static void xform_native(arc_ctx *ctx) {
  const uint32_t sp0 = ctx->r[13];
  const int32_t count = (int32_t)ctx->r[1];
  uint32_t src = ctx->r[2];
  ARC_SW(sp0 - 20u, ctx->r[4]); ARC_SW(sp0 - 16u, ctx->r[5]); ARC_SW(sp0 - 12u, ctx->r[6]);
  ARC_SW(sp0 - 8u, ctx->r[7]); ARC_SW(sp0 - 4u, ctx->r[14]);
  const uint32_t obj = ARC_LW(ctx->r[0] + 0xccu);
  const float32x4_t scale = ld4f(0x810b35ecu), offs = ld4f(0x810b35fcu);   /* literales del codigo */
  uint32_t idx = ARC_LW(obj), nidx = ARC_LW(obj + 4u), nvtx = ARC_LW(obj + 8u);
  uint32_t r7 = ARC_LW(obj + 0xcu), r5 = ARC_LW(obj + 0x10u), ip = nvtx;
  if (count > 0) {
    float32x4_t v = offs, res = offs;
    /* NaN y denormales como NEON de ARMv7, con las funciones del codigo generado; las constantes se preparan fuera del
     * bucle y no se vuelve a hacer flush-to-zero de un resultado que ya lo tiene hecho (ARC_QADD(a, ARC_QMUL(b, c))). */
    const float32x4_t k_s = arc_qftz(scale), k_o = arc_qftz(offs);
    for (int32_t i = 0; i < count; i++) {
      v = ld4f(src);
      const uint32_t prev = idx, flag = ARC_LW(src + 0xcu);
      res = arc_qfix(vaddq_f32(k_o, arc_qfix(vmulq_f32(k_s, arc_qftz(v)))));
      nvtx++;
      src += 16u;
      st4f(r7, res);
      r7 += 16u;
      idx = prev + 1u;
      if (flag != 0x8000u && (int32_t)idx > 2) {
        const uint32_t x = flag == 1u ? prev - 1u : prev - 2u;
        const uint32_t y = flag == 1u ? prev - 2u : prev - 1u;
        ip = x;
        nidx += 3u;
        ARC_SW(r5, x);
        ARC_SW(r5 + 4u, y);
        ARC_SW(r5 + 8u, prev);
        r5 += 12u;
      }
    }
    vst1q_f32((float *)&ctx->d[4], v);
    vst1q_f32((float *)&ctx->d[6], res);
    ctx->n = 0; ctx->z = 1; ctx->c = 1; ctx->v = 0;            /* cmp r6, count al salir */
  } else {
    ctx->n = (uint32_t)count >> 31; ctx->z = count == 0; ctx->c = 1; ctx->v = 0;   /* cmp r3, #0 */
  }
  vst1q_f32((float *)&ctx->d[0], scale);
  vst1q_f32((float *)&ctx->d[2], offs);
  ARC_SW(obj, idx); ARC_SW(obj + 4u, nidx); ARC_SW(obj + 8u, nvtx); ARC_SW(obj + 0xcu, r7); ARC_SW(obj + 0x10u, r5);
  ctx->r[0] = obj; ctx->r[1] = idx; ctx->r[2] = nidx; ctx->r[3] = nvtx; ctx->r[12] = ip;
  ctx->r[4] = ARC_LW(sp0 - 20u); ctx->r[5] = ARC_LW(sp0 - 16u); ctx->r[6] = ARC_LW(sp0 - 12u);
  ctx->r[7] = ARC_LW(sp0 - 8u); ctx->r[15] = ARC_LW(sp0 - 4u);
}

/* ======================================================================== interruptores */

void arc_hot_81118b58(arc_ctx *ctx) {
  if (arc_hot_flags & 1u) part_native(ctx);
  else arc_81118b58t_sub_81118b58_t(ctx);
}
void arc_hot_8110e65c(arc_ctx *ctx) {
  if (arc_hot_flags & 2u) mat_native(ctx);
  else arc_8110e65ct_sub_8110e65c_t(ctx);
}
void arc_hot_810b31ce(arc_ctx *ctx) {
  if (arc_hot_flags & 2u) vtx_native(ctx);
  else arc_810b31cet_sub_810b31ce_t(ctx);
}
void arc_hot_810b354e(arc_ctx *ctx) {
  if (arc_hot_flags & 2u) xform_native(ctx);
  else arc_810b354et_sub_810b354e_t(ctx);
}
