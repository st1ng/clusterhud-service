/* ric_clear - ends the guidance the someip-ric back end left on the cluster when the service died.
 *
 * The back end writes $CHS_SHM_DIR/clusterhud-ric-marker ("ric <a.b.c.d> <port> <handle>") once it has drawn, and
 * removes it after its own cancel. If the marker is still there, this tool connects to the service, opens the session
 * the documented way (ric_create - the cluster gives the same instance handle, 0xC8, to every client seen) and sends
 * ric_dispose with that handle (SOMEIP.md section 3, method 0007): the documented way to end a guidance session. Then it removes
 * the marker.
 *
 * It does nothing while BMW's own navigation guides ($CHS_SHM_DIR/clusterhud-ric-factory names a display): what is
 * on the cluster is then BMW's, and the factory rule says send nothing.
 *
 * Exit 0: nothing to do or cleared; 1: the cluster could not be reached (the marker is kept). Written for the unit too:
 * only the port header, the back end's socket layer, no stdio.
 */
#include "../src/port/chs_port.h"
#include "someip_ric/ric_wire.c"
#include "someip_ric/ric_sock.c"
#include "someip_ric/ric_factory.c"
#include "someip_ric/ric_client.h"

static void say(const char *s) { if (write(1, s, strlen(s)) < 0) { /* nothing */ } }

static unsigned read_file(const char *path, char *buf, unsigned cap)
{
  int fd = open(path, O_RDONLY);
  long r;
  if (fd < 0) return 0;
  r = (long)read(fd, buf, cap - 1);
  close(fd);
  if (r <= 0) return 0;
  buf[r] = 0;
  return (unsigned)r;
}

int main(void)
{
  char dir[160], path[220], buf[96], addr[40];
  const char *d = getenv("CHS_SHM_DIR");
  struct ric_client c;
  struct ric_msg a;
  uint32_t ip, handle = 0;
  uint16_t port;
  unsigned n, i, j;
  int rc, k;

  snprintf(dir, sizeof dir, "%s", (d && *d) ? d : "/dev/shmem");
  snprintf(path, sizeof path, "%s/clusterhud-ric-factory", dir);
  n = read_file(path, buf, sizeof buf);
  if (n && ric_factory_parse(buf, n)) { say("ric_clear: BMW navigation guides, nothing sent\n"); return 0; }
  snprintf(path, sizeof path, "%s/clusterhud-ric-marker", dir);
  n = read_file(path, buf, sizeof buf);
  if (!n || buf[0] != 'r' || buf[1] != 'i' || buf[2] != 'c' || buf[3] != ' ') { say("ric_clear: no marker\n"); return 0; }
  /* "ric a.b.c.d port handle" -> "a.b.c.d:port" */
  for (i = 4, j = 0; buf[i] && buf[i] != ' ' && j < sizeof addr - 8; i++) addr[j++] = buf[i];
  addr[j++] = ':';
  for (i++; buf[i] >= '0' && buf[i] <= '9' && j < sizeof addr - 1; i++) addr[j++] = buf[i];
  addr[j] = 0;
  if (ric_parse_addr(addr, &ip, &port)) { say("ric_clear: bad marker\n"); unlink(path); return 0; }
  for (i++; buf[i] >= '0' && buf[i] <= '9'; i++) handle = handle * 10u + (uint32_t)(buf[i] - '0');

  if (ric_client_connect(&c, ip, port, 3000)) { say("ric_clear: cluster not reached\n"); return 1; }
  /* the session again (the handle from the answer wins over the marker's) */
  for (k = 0; k < 3; k++) {
    n = ric_pl_create(c.frame + RIC_HDR, sizeof c.frame - RIC_HDR);
    rc = ric_client_call(&c, RIC_M_CREATE, n, &a, 2000);
    if (rc == 0 && a.len >= 4) { handle = ric_rd32(a.payload); break; }
  }
  n = ric_pl_handle(c.frame + RIC_HDR, sizeof c.frame - RIC_HDR, handle);
  rc = ric_client_call(&c, RIC_M_DISPOSE, n, &a, 2000);
  ric_client_close(&c);
  if (rc < 0) { say("ric_clear: no answer to ric_dispose\n"); return 1; }
  unlink(path);
  say(rc == 0 ? "ric_clear: guidance ended\n" : "ric_clear: ric_dispose refused\n");
  return 0;
}
