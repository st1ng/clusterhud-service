/* scale.c - chs_scale: nearest neighbour, aspect kept, integer only.
 * The source column / row for every destination one is stepped, not divided: one division per axis up front (shift and subtract),
 * then the quotient and remainder of the running position are carried along.
 */
#include "render.h"
#include "rutil.h"

/* For destination index d in 0..n-1 the source index floor((2d+1) * sw / (2n)) (the pixel centre), written to out[] without a division
 * per step. */
static void steps(uint16_t *out, uint32_t n, uint32_t sw)
{
  uint32_t D = 2u * n, q = chs_r_udiv(sw, D), r = sw - q * D, sq = chs_r_udiv(2u * sw, D), sr = 2u * sw - sq * D, d;
  for (d = 0; d < n; d++) {
    out[d] = (uint16_t)(q < sw ? q : sw - 1);
    q += sq;
    r += sr;
    if (r >= D) {
      r -= D;
      q++;
    }
  }
}

void chs_scale(const struct chs_picture *src, uint32_t *dst, uint16_t dw, uint16_t dh, uint32_t fill)
{
  static uint16_t xs[4096]; /* zero data: the source column of every destination column (a display is far narrower) */
  uint32_t sw, sh, tw, th, ox, oy, x, y, stride;
  if (!dst || !dw || !dh)
    return;
  for (x = 0; x < (uint32_t)dw * dh; x++)
    dst[x] = fill;
  if (!src || !src->argb || !src->w || !src->h || dw > 4096)
    return;
  sw = src->w;
  sh = src->h;
  stride = src->stride ? src->stride : sw * 4u;
  if (sw * dh > sh * dw) { /* wider than the target: the width fits */
    tw = dw;
    th = chs_r_udiv(sh * dw, sw);
  } else {
    th = dh;
    tw = chs_r_udiv(sw * dh, sh);
  }
  if (!tw)
    tw = 1;
  if (!th)
    th = 1;
  ox = (dw - tw) >> 1;
  oy = (dh - th) >> 1;
  steps(xs, tw, sw);
  {
    uint32_t q = 0, r = 0, D = 2u * th, sq, sr;
    q = chs_r_udiv(sh, D);
    r = sh - q * D;
    sq = chs_r_udiv(2u * sh, D);
    sr = 2u * sh - sq * D;
    for (y = 0; y < th; y++) {
      const uint32_t *row = (const uint32_t *)((const uint8_t *)src->argb + (q < sh ? q : sh - 1) * stride);
      uint32_t *d = dst + (oy + y) * dw + ox;
      for (x = 0; x < tw; x++)
        d[x] = row[xs[x]];
      q += sq;
      r += sr;
      if (r >= D) {
        r -= D;
        q++;
      }
    }
  }
}
