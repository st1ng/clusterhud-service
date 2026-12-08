/* dutil.h - integer helpers of the drawing helper. The helper runs in the app, so it stands alone: no libc, no service header.
 * On the head unit libc.so.3 has no __aeabi_uidiv / __aeabi_idiv, so a division by a variable is shift and subtract.
 * (The same few lines as src/render/rutil.h on purpose: neither side includes the other.)
 */
#ifndef CHSD_UTIL_H
#define CHSD_UTIL_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* a / b by shift and subtract, all 32 bits; b == 0 gives 0. */
static inline uint32_t chsd_udiv(uint32_t a, uint32_t b)
{
  uint32_t q = 0, r = 0;
  int i;
  if (!b)
    return 0;
  for (i = 31; i >= 0; i--) {
    r = (r << 1) | ((a >> i) & 1u);
    if (r >= b) {
      r -= b;
      q |= 1u << i;
    }
  }
  return q;
}

/* Byte loop instead of memset: nothing of libc is linked on the unit. */
static inline void chsd_zero(void *p, uint32_t n)
{
  volatile uint8_t *d = (volatile uint8_t *)p;
  while (n--)
    *d++ = 0;
}

/* Text building: s is a buffer of `size` bytes, *n the length so far; the NUL is always kept. Strings are UTF-8 and are cut only
 * between characters. */
static inline void chsd_put_u(char *s, unsigned size, unsigned *n, uint32_t v)
{
  char tmp[11];
  unsigned k = 0;
  do {
    uint32_t q = v / 10u; /* constant divisor */
    tmp[k++] = (char)('0' + (v - q * 10u));
    v = q;
  } while (v && k < sizeof tmp);
  while (k && *n + 1 < size)
    s[(*n)++] = tmp[--k];
  if (size)
    s[*n] = 0;
}

static inline void chsd_put_s(char *s, unsigned size, unsigned *n, const char *t)
{
  while (*t) {
    unsigned len = 1;
    uint8_t c = (uint8_t)*t;
    if (c >= 0xf0)
      len = 4;
    else if (c >= 0xe0)
      len = 3;
    else if (c >= 0xc0)
      len = 2;
    if (*n + len + 1 > size)
      break;
    while (len--)
      if (*t)
        s[(*n)++] = *t++;
  }
  if (size)
    s[*n] = 0;
}

#ifdef __cplusplus
}
#endif
#endif
