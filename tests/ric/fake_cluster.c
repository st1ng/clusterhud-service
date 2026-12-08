/* fake_cluster.c - see fake_cluster.h. Host only. */
#include "../../src/port/chs_port.h"
#include "fake_cluster.h"

static void be32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }
static uint32_t rd32(const uint8_t *p) { return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]; }
static uint32_t rd16(const uint8_t *p) { return ((uint32_t)p[0] << 8) | p[1]; }

int fake_start(struct fake_cluster *f)
{
  struct sockaddr_in a;
  socklen_t l = sizeof a;
  int one = 1;
  memset(f, 0, sizeof *f);
  f->cfd = -1;
  f->handle = 0xC8;
  f->lfd = socket(AF_INET, SOCK_STREAM, 0);
  if (f->lfd < 0) return -1;
  setsockopt(f->lfd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
  memset(&a, 0, sizeof a);
  a.sin_family = AF_INET;
  a.sin_addr.s_addr = htonl(0x7F000001);
  a.sin_port = 0;
  if (bind(f->lfd, (struct sockaddr *)&a, sizeof a) < 0 || listen(f->lfd, 4) < 0) return -1;
  getsockname(f->lfd, (struct sockaddr *)&a, &l);
  f->port = ntohs(a.sin_port);
  fcntl(f->lfd, F_SETFL, fcntl(f->lfd, F_GETFL, 0) | O_NONBLOCK);
  return 0;
}

static void put(struct fake_cluster *f, const uint8_t *b, uint32_t n)
{
  if (f->out_have + n > sizeof f->out) return;
  memcpy(f->out + f->out_have, b, n);
  f->out_have += n;
}

static void answer(struct fake_cluster *f, const uint8_t *req, uint8_t rc, const uint8_t *pl, uint32_t n)
{
  uint8_t h[16];
  int k;
  for (k = 0; k < (f->twice ? 2 : 1); k++) {
    if (f->cookie) {
      static const uint8_t ck[16] = { 0xFF, 0xFF, 0x80, 0x00, 0, 0, 0, 8, 0xDE, 0xAD, 0xBE, 0xEF, 1, 1, 2, 0 };
      put(f, ck, 16);
    }
    memcpy(h, req, 16);
    be32(h + 4, 8 + n);
    h[14] = rc ? 0x81 : 0x80;
    h[15] = rc;
    put(f, h, 16);
    if (n) put(f, pl, n);
  }
}

/* ---- firmware-like validation (docs/RIC_MODELS.md sections 2-4) ---- */
struct cur { const uint8_t *p; uint32_t n, at; int bad; };
static uint32_t c_take(struct cur *c, uint32_t k) { uint32_t a = c->at; if (c->bad || c->n - c->at < k) { c->bad = 1; return a; } c->at += k; return a; }
static uint32_t c8(struct cur *c) { uint32_t a = c_take(c, 1); return c->bad ? 0 : c->p[a]; }
static uint32_t c16(struct cur *c) { uint32_t a = c_take(c, 2); return c->bad ? 0 : rd16(c->p + a); }
static uint32_t c32(struct cur *c) { uint32_t a = c_take(c, 4); return c->bad ? 0 : rd32(c->p + a); }
static double cdbl(struct cur *c)
{
  uint32_t a = c_take(c, 8);
  uint64_t v; double d;
  if (c->bad) return 0;
  v = ((uint64_t)rd32(c->p + a) << 32) | rd32(c->p + a + 4);
  memcpy(&d, &v, sizeof d);
  return d;
}
/* string: u32 length | FEFF | UTF-16BE | 0000, at most 150 characters (the firmware's reader) */
static void cstr(struct cur *c, char *out, unsigned cap)
{
  uint32_t len = c32(c), a, i, o = 0;
  if (c->bad) return;
  if (len < 4 || (len & 1) || (len - 4) / 2 > 150) { c->bad = 1; return; }
  a = c_take(c, len);
  if (c->bad) return;
  if (c->p[a] != 0xFE || c->p[a + 1] != 0xFF || c->p[a + len - 2] || c->p[a + len - 1]) { c->bad = 1; return; }
  for (i = a + 2; i + 2 < a + len && o + 1 < cap; i += 2) out[o++] = c->p[i] ? '?' : (char)c->p[i + 1];
  if (out && cap) out[o] = 0;
}
/* array of fixed-size elements: u32 byte length, a whole number of elements, at most max of them */
static uint32_t carr(struct cur *c, uint32_t esize, uint32_t max)
{
  uint32_t len = c32(c);
  if (c->bad) return 0;
  if (len % esize || len / esize > max) { c->bad = 1; return 0; }
  c_take(c, len);
  return len / esize;
}

static struct fc_model *model_of(struct fake_cluster *f, uint32_t id, uint8_t type, int *other)
{
  unsigned i;
  *other = 0;
  for (i = 0; i < FC_MODELS; i++)
    if (f->model[i].used && f->model[i].id == id) {
      if (f->model[i].type != type) *other = 1;
      return &f->model[i];
    }
  for (i = 0; i < FC_MODELS; i++)
    if (!f->model[i].used) { f->model[i].used = 1; f->model[i].id = id; f->model[i].type = type; return &f->model[i]; }
  return 0;
}

uint8_t fake_validate(struct fake_cluster *f, uint16_t method, const uint8_t *pl, uint32_t n)
{
  struct cur c = { pl, n, 0, 0 }, u;
  uint32_t handle, id, ulen, choice, i, cnt;
  uint8_t type, want_choice;
  int other;
  char tmp[48];
  if (method != 0x0003 && method != 0x0009 && method != 0x000A && method != 0x000E) return 0;
  handle = c32(&c); id = c32(&c); type = (uint8_t)c8(&c); ulen = c32(&c); choice = c32(&c);
  if (c.bad) return 0x09;
  if (handle != f->handle) return 0x21;
  if (n - c.at < ulen) return 0x09;                 /* union length beyond the message */
  /* the model types each method's implementation takes, and the union member that type is read from */
  switch (method) {
  case 0x0003: want_choice = type == 0x03 ? 4 : 0; break;
  case 0x0009: want_choice = type == 0x11 ? 1 : type == 0x21 ? 2 : 0; break;
  case 0x000A: want_choice = type == 0x0F ? 1 : type == 0x1D ? 4 : type == 0x22 ? 5 : 0; break;
  default:     want_choice = type == 0x28 ? 2 : 0; break;
  }
  if (!want_choice) return 0x25;
  if (choice != want_choice) return 0x25;
  if (!model_of(f, id, type, &other)) return 0x26;
  if (other) return 0x27;
  u.p = pl + c.at; u.n = ulen; u.at = 0; u.bad = 0;  /* the member may be shorter than the length, never longer */
  if (method == 0x0003) {
    uint32_t rid = c32(&u);
    c8(&u); c16(&u); cstr(&u, tmp, sizeof tmp);
    if (u.bad) return 0x09;
    f->text_id = rid;
    snprintf(f->text_txt, sizeof f->text_txt, "%s", tmp);
    return 0;
  }
  c32(&u); c8(&u);                                    /* RICModelStruct: id, type */
  if (method == 0x000E) {
    uint32_t start, len, txt = 0xFFFFFFFFu;
    c8(&u); c8(&u);
    len = c32(&u); start = u.at;
    if (u.bad || u.n - u.at < len) return 0x09;
    for (cnt = 0; u.at < start + len; cnt++) {       /* RoadElementStruct: array of u32 (<= 2), u8, u8 */
      uint32_t k = c32(&u);
      if (u.bad || k % 4 || k / 4 > 2) return 0x09;
      if (k && cnt == 0) txt = rd32(u.p + u.at);
      c_take(&u, k); c8(&u); c8(&u);
      if (u.bad) return 0x09;
    }
    if (cnt > 10 || u.at != start + len) return 0x09;
    f->road_text = txt;
    return 0;
  }
  if (method == 0x000A && type == 0x1D) {            /* ManeuverDistance */
    c8(&u); cdbl(&u); carr(&u, 1, 5); cstr(&u, tmp, sizeof tmp);
    i = c8(&u); cdbl(&u);
    if (u.bad) return 0x09;
    snprintf(f->dist_txt, sizeof f->dist_txt, "%s", tmp);
    f->dist_unit = (uint8_t)i;
    return 0;
  }
  if (method == 0x000A && type == 0x22) {            /* ManeuverState: four thresholds, u8, u32 */
    cdbl(&u); cdbl(&u); cdbl(&u); cdbl(&u); c8(&u); c32(&u);
    return u.bad ? 0x09 : 0;
  }
  if (method == 0x000A) {                            /* ManeuverDescription */
    uint8_t valid, arrow;
    uint32_t road, st, dist;
    valid = (uint8_t)c8(&u); c8(&u); c32(&u); c8(&u); c32(&u);
    arrow = (uint8_t)c8(&u); road = c32(&u); st = c32(&u); c32(&u); dist = c32(&u);
    carr(&u, 4, 5); carr(&u, 4, 5); carr(&u, 4, 7);
    if (u.bad) return 0x09;
    f->desc_valid = valid; f->desc_arrow = arrow; f->desc_road = road; f->desc_state = st; f->desc_dist = dist;
    return 0;
  }
  if (type == 0x11) {                                /* CCPInfo */
    double d = cdbl(&u);
    c16(&u); cstr(&u, tmp, sizeof tmp); c8(&u);
    c8(&u); c8(&u); cdbl(&u); cdbl(&u); carr(&u, 1, 10);
    c32(&u); c16(&u); c16(&u); c16(&u);
    if (u.bad) return 0x09;
    f->ccp_m = d > 0 ? (uint32_t)d : 0;
    return 0;
  }
  {                                                  /* ManeuverListState */
    uint32_t cur = c32(&u);
    c32(&u);
    i = c8(&u);
    cdbl(&u); cdbl(&u); cdbl(&u); c32(&u);
    if (u.bad) return 0x09;
    f->mls_current = cur; f->mls_state = (uint8_t)i;
    return 0;
  }
}

static int has_model(const struct fake_cluster *f, uint32_t id, uint8_t type)
{
  unsigned i;
  for (i = 0; i < FC_MODELS; i++)
    if (f->model[i].used && f->model[i].id == id && f->model[i].type == type) return 1;
  return 0;
}

void fake_view(const struct fake_cluster *f, struct fc_view *v)
{
  memset(v, 0, sizeof *v);
  v->gstate = f->mls_state;
  v->ccp_m = f->ccp_m;
  if (f->mls_state != 2 || !has_model(f, f->mls_current, 0x0F)) return;
  v->arrow = f->desc_arrow;
  if (has_model(f, f->desc_dist, 0x1D)) {
    v->shown = 1;
    v->unit = f->dist_unit;
    snprintf(v->dist, sizeof v->dist, "%s", f->dist_txt);
  }
  if (has_model(f, f->desc_road, 0x28) && f->road_text == f->text_id && has_model(f, f->text_id, 0x03))
    snprintf(v->road, sizeof v->road, "%s", f->text_txt);
}

static void handle_msg(struct fake_cluster *f, const uint8_t *m, uint32_t total)
{
  uint8_t vrc = 0;
  struct fc_msg *r;
  uint16_t method = (uint16_t)rd16(m + 2);
  if (f->n < FC_MAX_MSGS) {
    r = &f->msg[f->n++];
    r->service = (uint16_t)rd16(m);
    r->method = method;
    r->client = (uint16_t)rd16(m + 8);
    r->session = (uint16_t)rd16(m + 10);
    r->iface = m[13];
    r->type = m[14];
    r->len = total - 16;
    memcpy(r->pl, m + 16, r->len < FC_MAX_PL ? r->len : FC_MAX_PL);
  } else {
    r = 0;
  }
  if (f->validate && m[14] == 0x00 && (method == 0x0001 || method == 0x0007)) {
    /* a new session or its end: the session's models are gone */
    memset(f->model, 0, sizeof f->model);
    f->mls_state = 0;
    f->mls_current = 0xFFFFFFFFu;
  }
  if (f->validate && m[14] == 0x00) {
    vrc = fake_validate(f, method, m + 16, total - 16);
    if (vrc) f->bad++;
    if (r) r->rc = vrc;
  }
  if (f->silent || m[14] != 0x00) return;
  if (method == 0x0001) {
    uint8_t pl[4 + 488];
    unsigned i;
    be32(pl, f->handle);
    for (i = 0; i < 488; i++) pl[4 + i] = (uint8_t)i;
    answer(f, m, 0, pl, sizeof pl);
  } else if (vrc) {
    answer(f, m, vrc, 0, 0);
  } else if (method >= 0x0009 && f->unknown_once) {
    f->unknown_once = 0;
    answer(f, m, 0x21, 0, 0);
  } else {
    answer(f, m, 0, 0, 0);
  }
}

void fake_step(struct fake_cluster *f)
{
  if (f->cfd < 0 && f->lfd >= 0) {
    int c = accept(f->lfd, 0, 0);
    if (c >= 0) {
      int one = 1;
      fcntl(c, F_SETFL, fcntl(c, F_GETFL, 0) | O_NONBLOCK);
#ifdef SO_NOSIGPIPE
      setsockopt(c, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
#endif
      (void)one;
      f->cfd = c;
      f->accepted++;
      f->in_have = f->out_have = f->out_sent = 0;
    }
  }
  if (f->cfd < 0) return;
  for (;;) {
    long r = recv(f->cfd, f->in + f->in_have, sizeof f->in - f->in_have, 0);
    if (r == 0) { fake_drop(f); return; }
    if (r < 0) break;
    f->in_have += (uint32_t)r;
  }
  while (f->in_have >= 16) {
    uint32_t total = 8 + rd32(f->in + 4);
    if (f->in_have < total) break;
    handle_msg(f, f->in, total);
    memmove(f->in, f->in + total, f->in_have - total);
    f->in_have -= total;
  }
  if (f->out_sent < f->out_have) {
    uint32_t n = f->split ? 1 : f->out_have - f->out_sent;
    long w = send(f->cfd, f->out + f->out_sent, n, 0);
    if (w > 0) f->out_sent += (uint32_t)w;
    if (f->out_sent == f->out_have) f->out_sent = f->out_have = 0;
  }
}

void fake_drop(struct fake_cluster *f)
{
  if (f->cfd >= 0) close(f->cfd);
  f->cfd = -1;
  f->in_have = f->out_have = f->out_sent = 0;
}

void fake_stop(struct fake_cluster *f)
{
  fake_drop(f);
  if (f->lfd >= 0) close(f->lfd);
  f->lfd = -1;
}

int fake_count(const struct fake_cluster *f, uint16_t method)
{
  int i, c = 0;
  for (i = 0; i < f->n; i++)
    if (f->msg[i].method == method) c++;
  return c;
}

const struct fc_msg *fake_last(const struct fake_cluster *f, uint16_t method)
{
  int i;
  for (i = f->n - 1; i >= 0; i--)
    if (f->msg[i].method == method) return &f->msg[i];
  return 0;
}
