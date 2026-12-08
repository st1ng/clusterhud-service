/* ric_client.h - a small synchronous B006 client for the tools (tools/ric_send.c, tools/ric_clear.c): one request,
 * wait for its answer with a time-out. Header only (static functions) so a tool is one source file; it includes the
 * back end's wire and socket code. Not used by the service, which never waits. */
#ifndef RIC_CLIENT_H
#define RIC_CLIENT_H

#include "ric_wire.h"
#include "ric_sock.h"

struct ric_client {
  int fd;
  uint16_t session;
  struct ric_rx rx;
  uint8_t frame[700];
  void (*on_msg)(const struct ric_msg *m, void *user); /* every message received, may be NULL */
  void *user;
};

static inline uint32_t ric_client_ms(void)
{
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (uint32_t)ts.tv_sec * 1000u + (uint32_t)(ts.tv_nsec >> 20); /* ~ms; only differences are used */
}

/* 0 when connected within ms */
static inline int ric_client_connect(struct ric_client *c, uint32_t ip, uint16_t port, uint32_t ms)
{
  uint32_t t0 = ric_client_ms();
  memset(c, 0, sizeof *c);
  c->fd = ric_tcp_start(ip, port);
  if (c->fd < 0) return -1;
  while (!ric_tcp_connected(c->fd)) {
    if ((int32_t)(ric_client_ms() - t0) > (int32_t)ms) { ric_tcp_close(c->fd); c->fd = -1; return -1; }
    usleep(5000);
  }
  return 0;
}

static inline int ric_client_send_all(struct ric_client *c, const uint8_t *b, unsigned n, uint32_t ms)
{
  uint32_t t0 = ric_client_ms();
  while (n) {
    long w = ric_tcp_send(c->fd, b, n);
    if (w < 0) return -1;
    if (w == 0) {
      if ((int32_t)(ric_client_ms() - t0) > (int32_t)ms) return -1;
      usleep(2000);
      continue;
    }
    b += w;
    n -= (unsigned)w;
  }
  return 0;
}

/* Sends a request whose payload is at c->frame + RIC_HDR (n bytes) and waits for the answer with the same session.
 * Returns the return code (0..255) with *ans filled (payload valid until the next call), -1 on time-out or error. */
static inline int ric_client_call(struct ric_client *c, uint16_t method, unsigned n, struct ric_msg *ans, uint32_t ms)
{
  unsigned len, room;
  uint32_t t0 = ric_client_ms();
  c->session = (uint16_t)(c->session + 1u);
  if (!c->session) c->session = 1;
  len = ric_frame(c->frame, sizeof c->frame, method, c->session, RIC_T_REQUEST, c->frame + RIC_HDR, n);
  if (!len || ric_client_send_all(c, c->frame, len, ms) < 0) return -1;
  for (;;) {
    uint8_t *p = ric_rx_space(&c->rx, &room);
    long r = room ? ric_tcp_recv(c->fd, p, room) : 0;
    if (r < 0) return -1;
    if (r > 0) ric_rx_commit(&c->rx, (unsigned)r);
    while (ric_rx_next(&c->rx, ans)) {
      if (c->on_msg) c->on_msg(ans, c->user);
      if (ans->service == RIC_SVC_GUIDANCE && ans->session == c->session &&
          (ans->type == RIC_T_RESPONSE || ans->type == RIC_T_ERROR))
        return ans->rc;
    }
    if (c->rx.bad) return -1;
    if ((int32_t)(ric_client_ms() - t0) > (int32_t)ms) return -1;
    if (r == 0) usleep(5000);
  }
}

/* Reads whatever comes for ms (answers to earlier calls, copies, events) and hands it to on_msg. */
static inline void ric_client_drain(struct ric_client *c, uint32_t ms)
{
  unsigned room;
  struct ric_msg m;
  uint32_t t0 = ric_client_ms();
  while ((int32_t)(ric_client_ms() - t0) <= (int32_t)ms) {
    uint8_t *p = ric_rx_space(&c->rx, &room);
    long r = room ? ric_tcp_recv(c->fd, p, room) : 0;
    if (r < 0) return;
    if (r > 0) ric_rx_commit(&c->rx, (unsigned)r);
    while (ric_rx_next(&c->rx, &m))
      if (c->on_msg) c->on_msg(&m, c->user);
    if (r == 0) usleep(5000);
  }
}

static inline void ric_client_close(struct ric_client *c)
{
  ric_tcp_close(c->fd);
  c->fd = -1;
}

#endif
