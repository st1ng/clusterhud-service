/* net.h - the UDP socket the service listens on. On a computer it calls the
 * system; on the head unit the socket functions live in libsocket.so.3 and are
 * looked up with dlopen/dlsym (docs/BUILD_RULES.md rule 6). */
#ifndef CHS_NET_H
#define CHS_NET_H

#include <stdint.h>

struct chs_addr { uint32_t ip; uint16_t port; uint16_t pad; }; /* host byte order */

/* Binds 127.0.0.1:port. Returns the descriptor, -1 when the port is taken
 * (another service runs), -2 when sockets are not available at all. */
int  chs_net_open(uint16_t port);
void chs_net_close(int fd);
/* Waits up to ms for a datagram. 1 when one can be read, 0 on timeout. */
int  chs_net_wait(int fd, int ms);
/* Reads one datagram (does not block after chs_net_wait said 1). Returns its
 * length, or -1 when none is waiting. */
int  chs_net_recv(int fd, void *buf, unsigned n, struct chs_addr *from);
int  chs_net_send(int fd, const void *buf, unsigned n, const struct chs_addr *to);

#endif
