/* net.h - the library's only contact with sockets.
 *
 * One UDP socket, connected to the service on 127.0.0.1: only the service's datagrams reach it, so no sender check is
 * needed. On a computer the system calls are used directly. On the head unit the socket functions live in libsocket.so.3,
 * which the stand-in link does not name, so they are looked up with dlsym once, in chs_net_open(); only socket, connect,
 * send and recv are used, the four calls nbtevo-carplay-advanced's kombi.h already makes on the unit (kombi.h:726-750).
 * No call blocks: MSG_DONTWAIT on every send and recv, and O_NONBLOCK on the descriptor. Static inline: only
 * clusterhud_client.c includes it.
 */
#ifndef CHS_CLIENT_NET_H
#define CHS_CLIENT_NET_H

#include "../port/chs_port.h"

struct chs_net {
  int   fd;
  int     (*f_socket)(int, int, int);
  int     (*f_connect)(int, const void *, unsigned);
  ssize_t (*f_send)(int, const void *, size_t, int);
  ssize_t (*f_recv)(int, void *, size_t, int);
};

/* Returns the descriptor (non-blocking) or -1. */
static inline int chs_net_open(struct chs_net *n, unsigned port)
{
  struct chs_sockaddr_in sa;
  int fl;
  memset(n, 0, sizeof *n);
  n->fd = -1;
#ifdef CHS_HOST
  n->f_socket = socket;
  n->f_connect = (int (*)(int, const void *, unsigned))connect;
  n->f_send = send;
  n->f_recv = recv;
#else
  {
    void *h = dlopen(CHS_LIBSOCKET, RTLD_NOW); /* the handle stays open for the life of the process */
    if (!h) return -1;
    *(void **)&n->f_socket = dlsym(h, "socket");
    *(void **)&n->f_connect = dlsym(h, "connect");
    *(void **)&n->f_send = dlsym(h, "send");
    *(void **)&n->f_recv = dlsym(h, "recv");
    if (!n->f_socket || !n->f_connect || !n->f_send || !n->f_recv) return -1;
  }
#endif
  n->fd = n->f_socket(AF_INET, SOCK_DGRAM, 0);
  if (n->fd < 0) return -1;
  fl = fcntl(n->fd, F_GETFL, 0);
  fcntl(n->fd, F_SETFL, fl | O_NONBLOCK);
  chs_sa_set(&sa, 0x7F000001u, (uint16_t)port);
  if (n->f_connect(n->fd, &sa, sizeof sa) < 0) {
    close(n->fd);
    n->fd = -1;
    return -1;
  }
  return n->fd;
}

static inline int chs_net_send(struct chs_net *n, const void *buf, unsigned len)
{
  if (n->fd < 0) return -1;
  return (int)n->f_send(n->fd, buf, len, MSG_DONTWAIT);
}

/* Bytes read, 0 when nothing is waiting. */
static inline int chs_net_recv(struct chs_net *n, void *buf, unsigned cap)
{
  ssize_t r;
  if (n->fd < 0) return 0;
  r = n->f_recv(n->fd, buf, cap, MSG_DONTWAIT);
  return r <= 0 ? 0 : (int)r;
}

static inline void chs_net_close(struct chs_net *n)
{
  if (n->fd >= 0) close(n->fd);
  n->fd = -1;
}

#endif
