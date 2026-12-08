/* util.h - small helpers shared by the service (and usable by the client).
 * Everything here is header-only and follows docs/BUILD_RULES.md: no floating
 * point, no division by a variable, no allocation.
 */
#ifndef CHS_UTIL_H
#define CHS_UTIL_H

#include <stdint.h>

/* Shift-subtract division (rule 3: QNX libc has no __aeabi_uidivmod).
 * Division by 0 returns 0xFFFFFFFF. 32 iterations, so keep it off hot paths. */
static inline uint32_t chs_udivmod(uint32_t n, uint32_t d, uint32_t *rem)
{
  uint32_t q = 0, r = 0;
  int i;
  if (d == 0) {
    if (rem) *rem = n;
    return 0xFFFFFFFFu;
  }
  for (i = 31; i >= 0; i--) {
    uint32_t top = r >> 31; /* r < d <= 2^32-1, but r<<1 may carry out */
    r = (r << 1) | ((n >> i) & 1u);
    if (top || r >= d) {
      r -= d;
      q |= 1u << i;
    }
  }
  if (rem) *rem = r;
  return q;
}
static inline uint32_t chs_udiv(uint32_t n, uint32_t d) { return chs_udivmod(n, d, 0); }
static inline uint32_t chs_umod(uint32_t n, uint32_t d)
{
  uint32_t r;
  (void)chs_udivmod(n, d, &r);
  return r;
}

/* Wrap-safe difference of two millisecond stamps: positive when `a` is later. */
static inline int32_t chs_since(uint32_t a, uint32_t b) { return (int32_t)(a - b); }

static inline unsigned chs_slen(const char *s)
{
  unsigned n = 0;
  while (s[n]) n++;
  return n;
}

/* Copies at most n-1 bytes and always terminates (n > 0). Returns the length
 * of the result. */
static inline unsigned chs_scopy(char *dst, const char *src, unsigned n)
{
  unsigned i = 0;
  if (n == 0) return 0;
  while (i + 1 < n && src[i]) {
    dst[i] = src[i];
    i++;
  }
  dst[i] = 0;
  return i;
}

static inline int chs_seq(const char *a, const char *b)
{
  while (*a && *a == *b) {
    a++;
    b++;
  }
  return *a == *b;
}

/* Appends src to dst (size n); returns the new length. */
static inline unsigned chs_scat(char *dst, const char *src, unsigned n)
{
  unsigned l = chs_slen(dst);
  return l + chs_scopy(dst + l, src, n - l);
}

/* 8 lower-case hex digits and a NUL. */
static inline void chs_hex8(char *out, uint32_t v)
{
  int i;
  for (i = 7; i >= 0; i--) {
    unsigned x = v & 15u;
    out[i] = (char)(x < 10 ? '0' + x : 'a' + (x - 10));
    v >>= 4;
  }
  out[8] = 0;
}

/* Decimal digits of v into out (at least 11 bytes); returns the length. */
static inline unsigned chs_dec(char *out, uint32_t v)
{
  char tmp[11];
  unsigned n = 0, i;
  do {
    uint32_t r;
    v = chs_udivmod(v, 10, &r);
    tmp[n++] = (char)('0' + r);
  } while (v);
  for (i = 0; i < n; i++) out[i] = tmp[n - 1 - i];
  out[n] = 0;
  return n;
}

/* Monotonic milliseconds (util.c). The core's own clock is replaceable, see
 * core.h; this is the real one. Wraps after about 49 days: compare with
 * chs_since(). */
uint32_t chs_mono_ms(void);

#endif
