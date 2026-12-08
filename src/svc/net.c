#include "../port/chs_port.h"
#include "net.h"

/* The socket calls, reached the same way on both builds: on the head unit they are looked up in libsocket.so.3 with dlsym
 * (docs/BUILD_RULES.md rule 6, the way nbtevo-carplay-advanced's kombi.h does it). socket and bind, recvfrom, sendto: the
 * names are libsocket's own; kombi.h verifies socket/connect/send/recv, these three are written from the BSD API [U]. */
static struct {
  int (*socket)(int, int, int);
  int (*bind)(int, const void *, unsigned);
  long (*recvfrom)(int, void *, size_t, int, void *, unsigned *);
  long (*sendto)(int, const void *, size_t, int, const void *, unsigned);
  int ready;
} S;

static int load(void)
{
  if (S.ready) return 0;
#ifdef CHS_HOST
  S.socket = (int (*)(int, int, int))socket;
  S.bind = (int (*)(int, const void *, unsigned))bind;
  S.recvfrom = (long (*)(int, void *, size_t, int, void *, unsigned *))recvfrom;
  S.sendto = (long (*)(int, const void *, size_t, int, const void *, unsigned))sendto;
#else
  {
    void *h = dlopen(CHS_LIBSOCKET, RTLD_NOW);
    if (!h) return -1;
    *(void **)&S.socket = dlsym(h, "socket");
    *(void **)&S.bind = dlsym(h, "bind");
    *(void **)&S.recvfrom = dlsym(h, "recvfrom");
    *(void **)&S.sendto = dlsym(h, "sendto");
    if (!S.socket || !S.bind || !S.recvfrom || !S.sendto) return -1;
  }
#endif
  S.ready = 1;
  return 0;
}

int chs_net_open(uint16_t port)
{
  struct chs_sockaddr_in sa;
  int fd;
  if (load() < 0) return -2;
  fd = S.socket(AF_INET, SOCK_DGRAM, 0);
  if (fd < 0) return -2;
  chs_sa_set(&sa, 0x7F000001u, port);
  if (S.bind(fd, &sa, sizeof sa) < 0) {
    close(fd);
    return -1; /* the port is the lock: another service runs */
  }
  return fd;
}

void chs_net_close(int fd)
{
  if (fd >= 0) close(fd);
}

/* A datagram is waiting: a one-byte peek that does not block. A zero-length datagram answers 0, nothing waiting answers -1. */
#ifndef CHS_HOST
static int pending(int fd)
{
  char b;
  return S.recvfrom(fd, &b, 1, MSG_PEEK | MSG_DONTWAIT, 0, 0) >= 0;
}
#endif

int chs_net_wait(int fd, int ms)
{
  if (fd < 0) return 0;
  if (ms < 0) ms = 0;
#ifdef CHS_HOST
  {
    fd_set rs;
    struct timeval tv;
    if (fd >= FD_SETSIZE) return 0;
    FD_ZERO(&rs);
    FD_SET(fd, &rs);
    tv.tv_sec = ms / 1000;
    tv.tv_usec = (ms % 1000) * 1000;
    return select(fd + 1, &rs, 0, 0, &tv) > 0;
  }
#else
  /* No select(): its fd_set layout and library are not among the checked things. Peek and sleep in 5 ms steps instead
   * (usleep, MSG_PEEK and MSG_DONTWAIT are all used on the unit by nbtevo-carplay-advanced); the tick is 50 ms, so a
   * datagram waits 5 ms at most. */
  for (;;) {
    int step;
    if (pending(fd)) return 1;
    if (ms <= 0) return 0;
    step = ms < 5 ? ms : 5;
    usleep((unsigned)step * 1000u);
    ms -= step;
  }
#endif
}

int chs_net_recv(int fd, void *buf, unsigned n, struct chs_addr *from)
{
  struct chs_sockaddr_in sa;
  unsigned sl = sizeof sa;
  long r;
  if (fd < 0) return -1;
#ifdef CHS_HOST
  if (!chs_net_wait(fd, 0)) return -1;
  r = S.recvfrom(fd, buf, n, 0, &sa, &sl);
#else
  r = S.recvfrom(fd, buf, n, MSG_DONTWAIT, &sa, &sl);
#endif
  if (r < 0) return -1;
  if (from) {
    chs_sa_get(&sa, &from->ip, &from->port);
    from->pad = 0;
  }
  return (int)r;
}

int chs_net_send(int fd, const void *buf, unsigned n, const struct chs_addr *to)
{
  struct chs_sockaddr_in sa;
  if (fd < 0) return -1;
  chs_sa_set(&sa, to->ip, to->port);
  return (int)S.sendto(fd, buf, n, 0, &sa, sizeof sa);
}
