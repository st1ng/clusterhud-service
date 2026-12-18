/* ipc: the UDP socket, datagram validation and the answer to each request. */
#include "svc.h"

uint32_t svc_epoch;

static int g_fd = -1;
static uint16_t g_port;
static volatile int g_woken;
static uint32_t g_evseq;

static union { uint64_t align; uint8_t b[CHS_MAX_DGRAM + 8]; } g_rx, g_tx;

/* One payload at a time, copied out of the datagram so every struct is read
 * from aligned memory (rule 9). */
static union {
  struct chs_m_hello hello;
  struct chs_m_where where;
  struct chs_guidance g;
  struct chs_m_draw draw;
  struct chs_m_bitmap bmp;
  struct chs_m_video vid;
  struct chs_m_pref pref;
  struct chs_m_seen seen;
  uint64_t align;
} g_pl;

int ipc_open(uint16_t port)
{
  g_port = port;
  g_fd = chs_net_open(port);
  return g_fd >= 0 ? 0 : g_fd;
}

void ipc_close(void)
{
  chs_net_close(g_fd);
  g_fd = -1;
}

void ipc_send(const struct chs_addr *to, uint16_t type, uint32_t session, uint32_t seq, const void *pl, unsigned n)
{
  struct chs_hdr h;
  if (n > CHS_MAX_DGRAM - sizeof h) return;
  h.magic = CHS_MAGIC;
  h.version = CHS_WIRE_VERSION;
  h.type = type;
  h.session = session;
  h.seq = seq;
  memcpy(g_tx.b, &h, sizeof h);
  if (n) memcpy(g_tx.b + sizeof h, pl, n);
  chs_net_send(g_fd, g_tx.b, (unsigned)sizeof h + n, to);
}

void ipc_ack(const struct chs_addr *to, uint32_t session, uint32_t seq, int code, const struct chs_limit *lim)
{
  struct chs_m_ack a;
  memset(&a, 0, sizeof a);
  a.code = code;
  a.epoch = svc_epoch;
  if (lim && (code == CHS_E_TOO_BIG || code == CHS_E_UNSUPPORTED)) a.limit = *lim; /* UNSUPPORTED names the limit for a drawing's text role */
  ipc_send(to, CHS_M_ACK, session, seq, &a, sizeof a);
}

void ipc_event(const struct svc_session *s, uint8_t type, uint8_t display, uint8_t area, uint8_t detail, const char *app)
{
  struct chs_m_event e;
  memset(&e, 0, sizeof e);
  e.ev.type = type;
  e.ev.display = display;
  e.ev.area = area;
  e.ev.detail = detail;
  if (app) chs_scopy(e.ev.app, app, sizeof e.ev.app);
  e.epoch = svc_epoch;
  ipc_send(&s->addr, CHS_M_EVENT, s->id, ++g_evseq, &e, sizeof e);
}

/* payload size per request type, -1 for a type that is not a request */
static int payload_size(unsigned type)
{
  switch (type) {
    case CHS_M_HELLO: return sizeof(struct chs_m_hello);
    case CHS_M_BEAT: case CHS_M_BYE: case CHS_M_CAPS_REQ: return 0;
    case CHS_M_CLAIM: case CHS_M_RELEASE: case CHS_M_URGENT:
    case CHS_M_AREA_REQ: case CHS_M_PROBE_REQ: return sizeof(struct chs_m_where);
    case CHS_M_GUIDANCE: return sizeof(struct chs_guidance);
    case CHS_M_DRAW: return sizeof(struct chs_m_draw);
    case CHS_M_BITMAP: return sizeof(struct chs_m_bitmap);
    case CHS_M_VIDEO: return sizeof(struct chs_m_video);
    case CHS_M_PREF_GET: case CHS_M_PREF_SET: return sizeof(struct chs_m_pref);
    case CHS_M_SEEN: return sizeof(struct chs_m_seen);
    default: return -1;
  }
}

static int app_ok(const char *a)
{
  unsigned i;
  if (a[15] != 0 || a[0] == 0) return 0;
  for (i = 0; a[i]; i++) {
    char c = a[i];
    if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-')) return 0;
  }
  return 1;
}

static void on_hello(const struct chs_hdr *h, const struct chs_addr *from)
{
  struct chs_m_welcome w;
  struct svc_session *s;
  if (g_pl.hello.abi != CHS_ABI) {
    ipc_ack(from, 0, h->seq, CHS_E_ABI, 0);
    return;
  }
  if (!app_ok(g_pl.hello.app)) {
    ipc_ack(from, 0, h->seq, CHS_E_ARG, 0);
    return;
  }
  {
    unsigned before = sess_count();
    s = sess_hello(g_pl.hello.app, g_pl.hello.pid, from);
    if (!s) {
      ipc_ack(from, 0, h->seq, CHS_E_NOT_ALLOWED, 0); /* table full */
      return;
    }
    s->last_seen = svc_now();
    if (sess_count() != before) {
      chs_log(1, "ipc: hello %s pid %u -> session %08x", s->app, (unsigned)s->pid, (unsigned)s->id);
      core_now_session_changed();
    }
  }
  memset(&w, 0, sizeof w);
  w.epoch = svc_epoch;
  w.lease_ms = CHS_LEASE_MS;
  w.abi = CHS_ABI;
  ipc_send(from, CHS_M_WELCOME, s->id, h->seq, &w, sizeof w);
}

static void on_request(const struct chs_hdr *h, const struct chs_addr *from, struct svc_session *s)
{
  struct chs_limit lim;
  uint32_t sid = h->session;
  int rc;
  memset(&lim, 0, sizeof lim);
  switch (h->type) {
    case CHS_M_BEAT:
      ipc_ack(from, sid, h->seq, CHS_OK, 0);
      break;
    case CHS_M_BYE:
      sess_drop(s);
      core_now_session_changed();
      core_pass();
      break;
    case CHS_M_CLAIM: {
      const struct chs_m_where *w = &g_pl.where;
      if (w->display >= CHS_DISPLAYS || w->area >= CHS_AREAS || w->kinds == 0 || (w->kinds & ~(uint8_t)KINDS_ALL)) rc = CHS_E_ARG;
      else rc = core_claim_check(s, w->display, w->area, w->kinds);
      if (rc == CHS_OK) rc = sess_claim(s, w);
      ipc_ack(from, sid, h->seq, rc, 0);
      core_pass();
      break;
    }
    case CHS_M_RELEASE:
      rc = sess_release(s, &g_pl.where);
      ipc_ack(from, sid, h->seq, rc, 0);
      core_pass();
      break;
    case CHS_M_URGENT:
      rc = sess_urgent(s, &g_pl.where, svc_now());
      ipc_ack(from, sid, h->seq, rc, 0);
      core_pass();
      break;
    case CHS_M_GUIDANCE:
      rc = sess_guidance(s, &g_pl.g, svc_now());
      if (rc == CHS_OK) rc = core_pass_sync(s->id, CHS_KIND_GUIDANCE, &lim);
      ipc_ack(from, sid, h->seq, rc, &lim);
      break;
    case CHS_M_DRAW: {
      const struct chs_drawing *dr = 0;
      const struct chs_m_draw *m = &g_pl.draw;
      rc = sess_draw_take(s, m, &lim, &dr);
      if (rc == 1) rc = CHS_OK; /* a newer drawing follows */
      else if (rc == CHS_OK && dr) {
        rc = core_draw_check(m->display, m->area, dr, &lim); /* a refused drawing never replaces the one that is shown */
        if (rc == CHS_OK) {
          sess_draw_commit(s, m->display, m->area);
          rc = core_pass_sync(s->id, CHS_KIND_DRAWING, &lim);
        }
      } else if (rc == CHS_OK) core_pass(); /* taken down: the area goes to the next one */
      ipc_ack(from, sid, h->seq, rc, &lim);
      break;
    }
    case CHS_M_BITMAP:
      rc = sess_bitmap(s, &g_pl.bmp, &lim);
      if (rc == CHS_OK) rc = core_pass_sync(s->id, CHS_KIND_BITMAP, &lim);
      ipc_ack(from, sid, h->seq, rc, &lim);
      break;
    case CHS_M_VIDEO: {
      uint32_t len = 0;
      rc = sess_video_stage(s, &g_pl.vid, &lim, &len);
      if (rc == 1) rc = CHS_OK; /* a newer unit follows */
      else if (rc == CHS_OK) rc = core_video_unit(s, &g_pl.vid, len, &lim);
      ipc_ack(from, sid, h->seq, rc, &lim);
      break;
    }
    case CHS_M_CAPS_REQ:
      ipc_send(from, CHS_M_CAPS, sid, h->seq, core_caps(), sizeof(struct chs_caps));
      break;
    case CHS_M_AREA_REQ: {
      struct chs_m_area a;
      memset(&a, 0, sizeof a);
      if (g_pl.where.display >= CHS_DISPLAYS || g_pl.where.area >= CHS_AREAS) {
        ipc_ack(from, sid, h->seq, CHS_E_ARG, 0);
        break;
      }
      a.display = g_pl.where.display;
      a.area = g_pl.where.area;
      core_area_info(a.display, a.area, &a.info);
      ipc_send(from, CHS_M_AREA, sid, h->seq, &a, sizeof a);
      break;
    }
    case CHS_M_PROBE_REQ:
      if (g_pl.where.display >= CHS_DISPLAYS || g_pl.where.area >= CHS_AREAS)
        ipc_ack(from, sid, h->seq, CHS_E_ARG, 0);
      else
        core_probe_request(from, sid, h->seq, g_pl.where.display, g_pl.where.area);
      break;
    case CHS_M_PREF_GET: {
      struct chs_m_pref r;
      if (g_pl.pref.key[sizeof g_pl.pref.key - 1] || !prefs_key_ok(g_pl.pref.key)) {
        ipc_ack(from, sid, h->seq, CHS_E_ARG, 0);
        break;
      }
      memset(&r, 0, sizeof r);
      chs_scopy(r.key, g_pl.pref.key, sizeof r.key);
      if (prefs_get(r.key, r.value, sizeof r.value) < 0) r.value[0] = 0;
      ipc_send(from, CHS_M_PREF, sid, h->seq, &r, sizeof r);
      break;
    }
    case CHS_M_PREF_SET:
      if (g_pl.pref.key[sizeof g_pl.pref.key - 1] || g_pl.pref.value[sizeof g_pl.pref.value - 1]) rc = CHS_E_ARG;
      else rc = prefs_set(g_pl.pref.key, g_pl.pref.value);
      ipc_ack(from, sid, h->seq, rc, 0);
      if (rc == 0) {
        chs_log(1, "prefs: %s=%s", g_pl.pref.key, g_pl.pref.value);
        core_prefs_changed();
      }
      break;
    case CHS_M_SEEN: /* fire and forget: the sender (the HMI's DSI thread) never reads an answer */
      core_seen(&g_pl.seen);
      break;
    default:
      break;
  }
}

static void on_datagram(unsigned n, const struct chs_addr *from)
{
  struct chs_hdr h;
  int need;
  struct svc_session *s = 0;
  if (n < sizeof h) return;
  memcpy(&h, g_rx.b, sizeof h);
  if (h.magic != CHS_MAGIC || h.version == 0) return;
  if (h.version > CHS_WIRE_VERSION) { /* a newer client: tell it, it speaks to us as the older one */
    ipc_ack(from, 0, h.seq, CHS_E_ABI, 0);
    return;
  }
  need = payload_size(h.type);
  if (need < 0) {
    ipc_ack(from, h.session, h.seq, CHS_E_UNSUPPORTED, 0);
    return;
  }
  if (n - sizeof h != (unsigned)need) return; /* wrong size for its type: dropped */
  memset(&g_pl, 0, sizeof g_pl);
  if (need) memcpy(&g_pl, g_rx.b + sizeof h, (unsigned)need);
  if (h.type == CHS_M_HELLO) {
    on_hello(&h, from);
    return;
  }
  if (h.session) {
    s = sess_lookup(h.session, from);
    if (!s) { /* stale sender: a late datagram must never touch the current owner */
      ipc_ack(from, h.session, h.seq, CHS_E_NOSVC, 0);
      return;
    }
    s->last_seen = svc_now();
  } else if (h.type != CHS_M_CAPS_REQ && h.type != CHS_M_AREA_REQ && h.type != CHS_M_PROBE_REQ &&
             h.type != CHS_M_PREF_GET && h.type != CHS_M_PREF_SET && h.type != CHS_M_SEEN) {
    ipc_ack(from, 0, h.seq, CHS_E_NOSVC, 0);
    return;
  }
  on_request(&h, from, s);
}

/* A back end's thread has an answer: one byte to our own port ends the wait in ipc_poll (a datagram shorter than a header is dropped by
 * on_datagram) and the flag makes the loop run the back ends' tick at once. */
void ipc_wake(void)
{
  struct chs_addr self;
  if (g_fd < 0) return;
  self.ip = 0x7F000001u;
  self.port = g_port;
  self.pad = 0;
  g_woken = 1;
  chs_net_send(g_fd, "W", 1, &self);
}

int ipc_woken(void)
{
  int w = g_woken;
  g_woken = 0;
  return w;
}

void ipc_poll(int timeout_ms)
{
  struct chs_addr from;
  int r, guard = 0;
  if (g_fd < 0) return;
  if (!chs_net_wait(g_fd, timeout_ms)) return;
  while (guard++ < 128 && (r = chs_net_recv(g_fd, g_rx.b, CHS_MAX_DGRAM + 1, &from)) >= 0) {
    if (r > CHS_MAX_DGRAM) continue;
    on_datagram((unsigned)r, &from);
  }
}
