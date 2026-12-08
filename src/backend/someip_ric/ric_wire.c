/* ric_wire.c - SOME/IP framing, RIC strings, the documented session calls and
 * TCP stream reassembly (see ric_wire.h for the sources). No allocation, no
 * division, no floating point. */
#include "../../port/chs_port.h"
#include "ric_wire.h"

#define RIC_COOKIE_CLIENT 0xFFFF0000u /* SOME/IP magic cookie, client to server */
#define RIC_COOKIE_SERVER 0xFFFF8000u /* ... server to client: skipped (someip_gate.py skips it too) */
#define RIC_LEN_SANE      0x100000u   /* a longer length word means the stream is not SOME/IP */

unsigned ric_frame(uint8_t *out, unsigned cap, uint16_t method, uint16_t session, uint8_t type,
                   const uint8_t *payload, unsigned n)
{
  if (cap < RIC_HDR || n > cap - RIC_HDR) return 0;
  ric_be16(out + 0, RIC_SVC_GUIDANCE);
  ric_be16(out + 2, method);
  ric_be32(out + 4, 8u + n);
  ric_be16(out + 8, RIC_CLIENT_ID);
  ric_be16(out + 10, session);
  out[12] = RIC_PROTO_VERSION;
  out[13] = RIC_IFACE_VERSION;
  out[14] = type;
  out[15] = 0;
  if (n && payload != out + RIC_HDR) memmove(out + RIC_HDR, payload, n);
  return RIC_HDR + n;
}

/* one code point from UTF-8; advances *s; bad input gives U+FFFD and eats one byte */
static uint32_t utf8_next(const unsigned char **s)
{
  const unsigned char *p = *s;
  uint32_t c = p[0], min;
  unsigned extra, i;
  if (c < 0x80) { *s = p + 1; return c; }
  if ((c & 0xE0) == 0xC0) { extra = 1; c &= 0x1F; min = 0x80; }
  else if ((c & 0xF0) == 0xE0) { extra = 2; c &= 0x0F; min = 0x800; }
  else if ((c & 0xF8) == 0xF0) { extra = 3; c &= 0x07; min = 0x10000; }
  else { *s = p + 1; return 0xFFFD; }
  for (i = 1; i <= extra; i++) {
    if ((p[i] & 0xC0) != 0x80) { *s = p + 1; return 0xFFFD; }
    c = (c << 6) | (p[i] & 0x3Fu);
  }
  *s = p + 1 + extra;
  if (c < min || c > 0x10FFFF || (c >= 0xD800 && c <= 0xDFFF)) return 0xFFFD;
  return c;
}

unsigned ric_string(uint8_t *out, unsigned cap, const char *utf8, unsigned max_chars)
{
  const unsigned char *s = (const unsigned char *)(utf8 ? utf8 : "");
  unsigned o = 6, units = 0;
  if (cap < 8) return 0;
  out[4] = 0xFE;
  out[5] = 0xFF;
  while (*s) {
    uint32_t c = utf8_next(&s);
    if (c > 0xFFFF) {
      uint32_t v = c - 0x10000u;
      if (units + 2 > max_chars || o + 4 + 2 > cap) break;
      ric_be16(out + o, 0xD800u | (v >> 10));
      ric_be16(out + o + 2, 0xDC00u | (v & 0x3FFu));
      o += 4;
      units += 2;
    } else {
      if (units + 1 > max_chars || o + 2 + 2 > cap) break;
      ric_be16(out + o, c);
      o += 2;
      units++;
    }
  }
  out[o] = 0;
  out[o + 1] = 0;
  o += 2;
  ric_be32(out, o - 4);
  return o;
}

unsigned ric_pl_create(uint8_t *out, unsigned cap)
{
  unsigned o = 0, k;
  /* three strings and three 32-bit numbers, no length word around them. The strings are the head unit's own
   * (NavNBTEvoController: "BMW.IC.Guidance", "ICGuidanceControl"); the call as a whole is checked by the cluster's
   * answer (handle 0xC8 + its model list, tests/ric/capture_g30high_session.txt) */
  k = ric_string(out + o, cap - o, "BMW.IC.Guidance", 64); if (!k) return 0; o += k;
  k = ric_string(out + o, cap - o, "ICGuidanceControl", 64); if (!k) return 0; o += k;
  k = ric_string(out + o, cap - o, "", 64); if (!k) return 0; o += k;
  if (cap - o < 12) return 0;
  ric_be32(out + o, 3); ric_be32(out + o + 4, 3); ric_be32(out + o + 8, 1);
  return o + 12;
}

unsigned ric_pl_handle(uint8_t *out, unsigned cap, uint32_t handle)
{
  if (cap < 4) return 0;
  ric_be32(out, handle);
  return 4;
}

/* ---- receive ---- */

void ric_rx_reset(struct ric_rx *rx)
{
  memset(rx, 0, sizeof *rx);
}

static void set_drop(struct ric_rx *rx, uint32_t n) { rx->drop = n; }

static void compact(struct ric_rx *rx)
{
  uint32_t d = rx->drop;
  if (!d) return;
  if (d >= rx->have) rx->have = 0;
  else {
    memmove(rx->buf, rx->buf + d, rx->have - d);
    rx->have -= d;
  }
  set_drop(rx, 0);
}

uint8_t *ric_rx_space(struct ric_rx *rx, unsigned *n)
{
  compact(rx);
  *n = RIC_RX_MAX - rx->have;
  return rx->buf + rx->have;
}

void ric_rx_commit(struct ric_rx *rx, unsigned n)
{
  uint8_t *p = rx->buf + rx->have;
  if (n > RIC_RX_MAX - rx->have) n = RIC_RX_MAX - rx->have;
  if (rx->skip) {
    uint32_t k = rx->skip < n ? rx->skip : n;
    rx->skip -= k;
    if (n > k) memmove(p, p + k, n - k);
    n -= k;
  }
  rx->have += n;
}

int ric_rx_next(struct ric_rx *rx, struct ric_msg *m)
{
  compact(rx);
  while (!rx->bad && rx->have >= RIC_HDR) {
    uint32_t id = ric_rd32(rx->buf), len = ric_rd32(rx->buf + 4), total;
    if (len < 8 || len > RIC_LEN_SANE) { rx->bad = 1; return 0; }
    total = 8u + len;
    if ((id == RIC_COOKIE_SERVER || id == RIC_COOKIE_CLIENT) && len == 8) {
      rx->cookies++;
      set_drop(rx, RIC_HDR);
      compact(rx);
      continue;
    }
    m->service = (uint16_t)(id >> 16);
    m->method = (uint16_t)id;
    m->client = (uint16_t)ric_rd16(rx->buf + 8);
    m->session = (uint16_t)ric_rd16(rx->buf + 10);
    m->proto = rx->buf[12];
    m->iface = rx->buf[13];
    m->type = rx->buf[14];
    m->rc = rx->buf[15];
    m->payload = rx->buf + RIC_HDR;
    m->full_len = len - 8u;
    if (total <= RIC_RX_MAX) {
      if (rx->have < total) return 0;
      m->len = len - 8u;
      set_drop(rx, total);
      return 1;
    }
    /* longer than the buffer: deliver what fits, drop the rest as it comes */
    if (rx->have < RIC_RX_MAX) return 0;
    m->len = RIC_RX_MAX - RIC_HDR;
    rx->skip = total - RIC_RX_MAX;
    set_drop(rx, RIC_RX_MAX);
    return 1;
  }
  return 0;
}
