/* most_port - two small parts of scenario (l) of tests/e2e/run.sh (factory signs forwarded by the HMI plugin, CHS_M_SEEN):
 *
 *   most_port listen PORTFILE LOGFILE   plays the MOST port of the service's UDP link (link_udp.c, CHS_MOST_UDP): binds a free
 *                                       port on 127.0.0.1, writes it to PORTFILE, then appends one line per call the service
 *                                       sends ("call <fkt hex>") to LOGFILE, until killed. Nothing is answered.
 *   most_port seen PORT FKT...          one SEEN datagram to the service on PORT, as the HMI plugin sends it while BMW's
 *                                       navigation draws on 82/00: what the HMI sees is the cluster's answers to the
 *                                       navigation's client (0x0101 -> 0x201f, ResultAck), one record per FKT (hex), 3 data
 *                                       bytes each ([handle][index]), different per record.
 */
#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "chs_wire.h"

static uint32_t fnv(const uint8_t *d, unsigned n) {
  uint32_t h = 2166136261u;
  unsigned i;
  for (i = 0; i < n; i++) h = (h ^ d[i]) * 16777619u;
  return h;
}

static int do_listen(const char *portfile, const char *logfile) {
  struct sockaddr_in a;
  socklen_t l = sizeof a;
  uint8_t b[4096];
  FILE *f;
  int s = socket(AF_INET, SOCK_DGRAM, 0);
  memset(&a, 0, sizeof a);
  a.sin_family = AF_INET;
  a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  if (s < 0 || bind(s, (struct sockaddr *)&a, sizeof a) || getsockname(s, (struct sockaddr *)&a, &l)) return 1;
  f = fopen(portfile, "w");
  if (!f) return 1;
  fprintf(f, "%d\n", ntohs(a.sin_port));
  fclose(f);
  for (;;) {
    long n = recv(s, b, sizeof b, 0);
    if (n < 9) continue; /* device u16, fblock, instance, function u16, op, length u16 (big-endian), data */
    f = fopen(logfile, "a");
    if (!f) return 1;
    fprintf(f, "call %03x\n", (unsigned)(b[4] << 8 | b[5]));
    fclose(f);
  }
}

static int do_seen(int port, int argc, char **argv) {
  struct chs_hdr h;
  struct chs_m_seen m;
  uint8_t dg[sizeof h + sizeof m];
  struct sockaddr_in to;
  int i, s;
  memset(&m, 0, sizeof m);
  for (i = 0; i < argc && i < CHS_SEEN_MAX; i++) {
    struct chs_seen_rec *r = &m.rec[i];
    const uint8_t d[3] = { 0, 5, (uint8_t)(0x40 + i) };
    r->src = 0x0101;
    r->dst = 0x201f;
    r->fb = 0x82;
    r->inst = 0;
    r->op = 0xD; /* ResultAck */
    r->n = sizeof d;
    r->fkt = (uint16_t)strtoul(argv[i], 0, 16);
    r->full = sizeof d;
    r->hash = fnv(d, sizeof d);
    memcpy(r->d, d, sizeof d);
  }
  m.count = (uint8_t)i;
  h.magic = CHS_MAGIC;
  h.version = CHS_WIRE_VERSION;
  h.type = CHS_M_SEEN;
  h.session = 0;
  h.seq = 1;
  memcpy(dg, &h, sizeof h);
  memcpy(dg + sizeof h, &m, sizeof m);
  memset(&to, 0, sizeof to);
  to.sin_family = AF_INET;
  to.sin_port = htons((uint16_t)port);
  to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  s = socket(AF_INET, SOCK_DGRAM, 0);
  if (s < 0 || sendto(s, dg, sizeof dg, 0, (struct sockaddr *)&to, sizeof to) != (long)sizeof dg) return 1;
  close(s);
  return 0;
}

int main(int argc, char **argv) {
  if (argc == 4 && !strcmp(argv[1], "listen")) return do_listen(argv[2], argv[3]);
  if (argc >= 4 && !strcmp(argv[1], "seen")) return do_seen(atoi(argv[2]), argc - 3, argv + 3);
  fprintf(stderr, "usage: most_port listen PORTFILE LOGFILE | most_port seen PORT FKT...\n");
  return 2;
}
