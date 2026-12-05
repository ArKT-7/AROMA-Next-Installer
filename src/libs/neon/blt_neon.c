/*
 * AROMA-Next-Installer — Native 32-bit ARGB8888 ARM NEON SIMD Kernels
 * Supports both arm64-v8a (AArch64) and armeabi-v7a (ARMv7 NEON).
 *
 * Internal CANVAS format: little-endian 0xAARRGGBB -> memory bytes [B, G, R, A].
 */
#include <arm_neon.h>

/* 128-bit NEON solid 32-bit fill (16 pixels/iter) */
static void ag_neon_fill32(color * dst, color val, int n) {
  int i = 0;
  uint32x4_t v = vdupq_n_u32((uint32_t) val);
  for (; i + 16 <= n; i += 16) {
    vst1q_u32((uint32_t *)(dst + i),      v);
    vst1q_u32((uint32_t *)(dst + i + 4),  v);
    vst1q_u32((uint32_t *)(dst + i + 8),  v);
    vst1q_u32((uint32_t *)(dst + i + 12), v);
  }
  for (; i + 4 <= n; i += 4) {
    vst1q_u32((uint32_t *)(dst + i), v);
  }
  for (; i < n; i++) {
    dst[i] = val;
  }
}

/* 128-bit NEON ARGB8888 -> Display 32-bit channel swizzle (16 pixels/iter)
 * Input memory bytes per pixel:  val[0]=B, val[1]=G, val[2]=R, val[3]=A
 * Output byte offsets:           rps=R_byte, gps=G_byte, bps=B_byte, aps=A_byte
 */
static void ag_neon_swizzle32_row(dword * dst, const color * src, int n,
                                  int rps, int gps, int bps, int aps) {
  /* Fast path: target framebuffer matches native ARGB8888 (BGRA byte order) */
  if (rps == 2 && gps == 1 && bps == 0 && aps == 3) {
    /* Force opaque alpha 0xFF in case any caller wrote 0x00RRGGBB */
    int i = 0;
    uint32x4_t amask = vdupq_n_u32(0xFF000000U);
    for (; i + 16 <= n; i += 16) {
      vst1q_u32((uint32_t *)(dst + i),      vorrq_u32(vld1q_u32((const uint32_t *)(src + i)),      amask));
      vst1q_u32((uint32_t *)(dst + i + 4),  vorrq_u32(vld1q_u32((const uint32_t *)(src + i + 4)),  amask));
      vst1q_u32((uint32_t *)(dst + i + 8),  vorrq_u32(vld1q_u32((const uint32_t *)(src + i + 8)),  amask));
      vst1q_u32((uint32_t *)(dst + i + 12), vorrq_u32(vld1q_u32((const uint32_t *)(src + i + 12)), amask));
    }
    for (; i + 4 <= n; i += 4) {
      vst1q_u32((uint32_t *)(dst + i), vorrq_u32(vld1q_u32((const uint32_t *)(src + i)), amask));
    }
    for (; i < n; i++) {
      dst[i] = ((dword) src[i]) | 0xFF000000U;
    }
    return;
  }

  int i = 0;
  const uint8_t * u_src = (const uint8_t *) src;
  uint8_t * u_dst       = (uint8_t *) dst;
  uint8x16_t alp16      = vdupq_n_u8(0xFF);
  for (; i + 16 <= n; i += 16) {
    uint8x16x4_t s = vld4q_u8(u_src + (i * 4));
    uint8x16x4_t d;
    d.val[bps] = s.val[0];
    d.val[gps] = s.val[1];
    d.val[rps] = s.val[2];
    d.val[aps] = alp16;
    vst4q_u8(u_dst + (i * 4), d);
  }
  uint8x8_t alp8 = vdup_n_u8(0xFF);
  for (; i + 8 <= n; i += 8) {
    uint8x8x4_t s = vld4_u8(u_src + (i * 4));
    uint8x8x4_t d;
    d.val[bps] = s.val[0];
    d.val[gps] = s.val[1];
    d.val[rps] = s.val[2];
    d.val[aps] = alp8;
    vst4_u8(u_dst + (i * 4), d);
  }
  int rsh = rps << 3;
  int gsh = gps << 3;
  int bsh = bps << 3;
  dword ash = 0xFFU << (aps << 3);
  for (; i < n; i++) {
    color c = src[i];
    dst[i] = (((dword) ag_r(c)) << rsh) |
             (((dword) ag_g(c)) << gsh) |
             (((dword) ag_b(c)) << bsh) |
             ash;
  }
}

/* 8-pixel NEON constant-color alpha blend onto ARGB8888 row (for ag_rectopa) */
static void ag_neon_blend_const_row(color * dst, color src_col, byte alpha, int n) {
  if (alpha == 0 || n <= 0) return;
  if (alpha == 255) {
    ag_neon_fill32(dst, src_col | 0xFF000000U, n);
    return;
  }
  byte inv = (byte)(255 - alpha);
  uint8x8_t va   = vdup_n_u8(alpha);
  uint8x8_t vinv = vdup_n_u8(inv);
  uint16x8_t sr  = vdupq_n_u16((uint16_t) ag_r(src_col) * (uint16_t) alpha + 128u);
  uint16x8_t sg  = vdupq_n_u16((uint16_t) ag_g(src_col) * (uint16_t) alpha + 128u);
  uint16x8_t sb  = vdupq_n_u16((uint16_t) ag_b(src_col) * (uint16_t) alpha + 128u);
  uint8x8_t valp = vdup_n_u8(0xFF);
  (void) va;

  int i = 0;
  uint8_t * p = (uint8_t *) dst;
  for (; i + 8 <= n; i += 8) {
    uint8x8x4_t d = vld4_u8(p + (i * 4));
    uint16x8_t rb = vmlal_u8(sb, d.val[0], vinv);
    uint16x8_t rg = vmlal_u8(sg, d.val[1], vinv);
    uint16x8_t rr = vmlal_u8(sr, d.val[2], vinv);
    d.val[0] = vshrn_n_u16(rb, 8);
    d.val[1] = vshrn_n_u16(rg, 8);
    d.val[2] = vshrn_n_u16(rr, 8);
    d.val[3] = valp;
    vst4_u8(p + (i * 4), d);
  }
  uint32_t na = (uint32_t) alpha + (alpha >> 7);
  uint32_t fa = 256u - na;
  uint32_t srb = (src_col & 0x00FF00FFu) * na;
  uint32_t sgv = (src_col & 0x0000FF00u) * na;
  for (; i < n; i++) {
    uint32_t dc = dst[i];
    uint32_t rb = (((dc & 0x00FF00FFu) * fa) + srb) >> 8;
    uint32_t g  = (((dc & 0x0000FF00u) * fa) + sgv) >> 8;
    dst[i] = 0xFF000000u | (rb & 0x00FF00FFu) | (g & 0x0000FF00u);
  }
}

/* 8-pixel NEON frame cross-fade (prev -> cur at alpha, for ag_sync_fade) */
static void ag_neon_blend_buf_row(color * dst, const color * prev, const color * cur,
                                  byte alpha, int n) {
  byte inv = (byte)(255 - alpha);
  uint8x8_t va   = vdup_n_u8(alpha);
  uint8x8_t vinv = vdup_n_u8(inv);
  uint16x8_t rnd = vdupq_n_u16(128u);
  uint8x8_t valp = vdup_n_u8(0xFF);

  int i = 0;
  const uint8_t * up = (const uint8_t *) prev;
  const uint8_t * uc = (const uint8_t *) cur;
  uint8_t * ud       = (uint8_t *) dst;
  for (; i + 8 <= n; i += 8) {
    uint8x8x4_t sp = vld4_u8(up + (i * 4));
    uint8x8x4_t sc = vld4_u8(uc + (i * 4));
    uint16x8_t rb = vmlal_u8(vmlal_u8(rnd, sp.val[0], vinv), sc.val[0], va);
    uint16x8_t rg = vmlal_u8(vmlal_u8(rnd, sp.val[1], vinv), sc.val[1], va);
    uint16x8_t rr = vmlal_u8(vmlal_u8(rnd, sp.val[2], vinv), sc.val[2], va);
    uint8x8x4_t out;
    out.val[0] = vshrn_n_u16(rb, 8);
    out.val[1] = vshrn_n_u16(rg, 8);
    out.val[2] = vshrn_n_u16(rr, 8);
    out.val[3] = valp;
    vst4_u8(ud + (i * 4), out);
  }
  uint32_t na = (uint32_t) alpha + (alpha >> 7);
  uint32_t fa = 256u - na;
  for (; i < n; i++) {
    uint32_t d = prev[i];
    uint32_t s = cur[i];
    if (s == d) {
      dst[i] = s | 0xFF000000u;
    } else {
      uint32_t rb = (((d & 0x00FF00FFu) * fa) + ((s & 0x00FF00FFu) * na)) >> 8;
      uint32_t g  = (((d & 0x0000FF00u) * fa) + ((s & 0x0000FF00u) * na)) >> 8;
      dst[i] = 0xFF000000u | (rb & 0x00FF00FFu) | (g & 0x0000FF00u);
    }
  }
}

/* 8-pixel NEON ARGB8888 -> RGB565 pack (legacy 16-bit fbdev compatibility) */
static void ag_neon_argb32_to_rgb565(word * dst, const color * src, int n) {
  int i = 0;
  const uint8_t * us = (const uint8_t *) src;
  for (; i + 8 <= n; i += 8) {
    uint8x8x4_t s = vld4_u8(us + (i * 4));
    uint16x8_t b5 = vshrq_n_u16(vmovl_u8(s.val[0]), 3);
    uint16x8_t g6 = vshlq_n_u16(vshrq_n_u16(vmovl_u8(s.val[1]), 2), 5);
    uint16x8_t r5 = vshlq_n_u16(vshrq_n_u16(vmovl_u8(s.val[2]), 3), 11);
    vst1q_u16((uint16_t *)(dst + i), vorrq_u16(vorrq_u16(r5, g6), b5));
  }
  for (; i < n; i++) {
    dst[i] = ag_rgbto16(src[i]);
  }
}
