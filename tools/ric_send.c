/* ric_send - sends one maneuver to a cluster's SOME/IP guidance service (B006) from the command line, for trying the
 * someip-ric back end's messages against an emulated cluster or a car. Host tool.
 *
 *   ric_send [-a ip:port] [-t seconds] [-c seconds] [-d] [-v] <maneuver> [metres] [road]
 *     -a   the service (default 160.48.199.96:30502; an HMIEmu run: its announced `tcp` port for 30502)
 *     -t   stay connected this long after sending, printing what comes (default 2)
 *     -c   then send the codec's cancel and stay connected this long
 *     -d   end with ric_dispose (the documented end of the session)
 *     -v   print every message received, with its bytes
 *   maneuver: straight, left, right, slight-left, slight-right, sharp-left, sharp-right, uturn, keep-left,
 *             keep-right, exit-left, exit-right, roundabout:<exit>, arrive, ferry
 *
 * It opens the session the documented way (ric_create, ric_initialize), prints the handle and the model list the
 * cluster returns (a capture of the cluster's own answer), maps the maneuver as the back end does, and sends the
 * model messages the firmware codec makes (docs/RIC_MODELS.md); a part it has no layout or code for is named and not
 * sent. Writes nothing anywhere but standard output.
 */
#include "../src/port/chs_port.h"
#include "someip_ric/ric_wire.c"
#include "someip_ric/ric_sock.c"
#include "someip_ric/ric_map.c"
#include "someip_ric/ric_codec_fw.c"
#include "someip_ric/ric_client.h"
#include "someip_ric/ric_model.h"

static int g_verbose;

static void hex(const uint8_t *p, unsigned n)
{
  unsigned i;
  for (i = 0; i < n; i++) printf("%02x%s", p[i], (i & 31) == 31 && i + 1 < n ? "\n      " : "");
  printf("\n");
}

static void on_msg(const struct ric_msg *m, void *user)
{
  (void)user;
  if (!g_verbose && m->type != RIC_T_NOTIFICATION) return;
  printf("< %04x.%04x session %04x type %02x rc %02x, %u bytes\n      ", m->service, m->method, m->session, m->type,
         m->rc, (unsigned)m->full_len);
  hex(m->payload, m->len);
}

static int parse_man(const char *s, struct chs_guidance *g)
{
  static const struct { const char *name; uint16_t man; uint8_t dir, sharp; int16_t angle; } t[] = {
    { "straight", CHS_MAN_CONTINUE, 0, 0, 0 },          { "left", CHS_MAN_TURN, CHS_DIR_LEFT, 0, -90 },
    { "right", CHS_MAN_TURN, CHS_DIR_RIGHT, 0, 90 },     { "slight-left", CHS_MAN_TURN, CHS_DIR_LEFT, CHS_SHARP_SLIGHT, -30 },
    { "slight-right", CHS_MAN_TURN, CHS_DIR_RIGHT, CHS_SHARP_SLIGHT, 30 },
    { "sharp-left", CHS_MAN_TURN, CHS_DIR_LEFT, CHS_SHARP_SHARP, -150 },
    { "sharp-right", CHS_MAN_TURN, CHS_DIR_RIGHT, CHS_SHARP_SHARP, 150 },
    { "uturn", CHS_MAN_UTURN, 0, 0, 180 },               { "keep-left", CHS_MAN_KEEP, CHS_DIR_LEFT, 0, -10 },
    { "keep-right", CHS_MAN_KEEP, CHS_DIR_RIGHT, 0, 10 }, { "exit-left", CHS_MAN_RAMP_OFF, CHS_DIR_LEFT, 0, -30 },
    { "exit-right", CHS_MAN_RAMP_OFF, CHS_DIR_RIGHT, 0, 30 }, { "arrive", CHS_MAN_ARRIVE, 0, 0, 0 },
    { "ferry", CHS_MAN_FERRY, 0, 0, 0 },
  };
  unsigned i;
  if (strncmp(s, "roundabout:", 11) == 0) {
    g->maneuver = CHS_MAN_ROUNDABOUT;
    g->junction = 1;
    g->exit_number = (uint8_t)atoi(s + 11);
    return 0;
  }
  for (i = 0; i < sizeof t / sizeof t[0]; i++)
    if (strcmp(s, t[i].name) == 0) {
      g->maneuver = t[i].man;
      g->direction = t[i].dir;
      g->sharpness = t[i].sharp;
      g->angle = t[i].angle;
      return 0;
    }
  return -1;
}

int main(int argc, char **argv)
{
  static const char *const part_name[] = { "road", "maneuver", "lanes", "distance" };
  static const uint8_t parts[] = { RIC_PART_ROAD, RIC_PART_MANEUVER, RIC_PART_LANES, RIC_PART_DISTANCE };
  const struct ric_codec *codec = &ric_codec_fw;
  struct chs_guidance g;
  struct ric_model m;
  struct ric_client c;
  struct ric_msg a;
  uint32_t ip = 0xA030C760u, handle;
  uint16_t port = 30502;
  int hold = 2, cancel = -1, dispose = 0, i, rc, k;
  unsigned n, p;

  memset(&g, 0, sizeof g);
  g.state = CHS_NAV_ACTIVE;
  g.index = 1;
  g.raw_type = 0xFFFF;
  g.distance_m = 300;
  for (i = 1; i < argc && argv[i][0] == '-'; i++) {
    if (!strcmp(argv[i], "-a") && i + 1 < argc) {
      if (ric_parse_addr(argv[++i], &ip, &port)) { fprintf(stderr, "ric_send: bad address %s\n", argv[i]); return 2; }
    } else if (!strcmp(argv[i], "-t") && i + 1 < argc) hold = atoi(argv[++i]);
    else if (!strcmp(argv[i], "-c") && i + 1 < argc) cancel = atoi(argv[++i]);
    else if (!strcmp(argv[i], "-d")) dispose = 1;
    else if (!strcmp(argv[i], "-v")) g_verbose = 1;
    else { fprintf(stderr, "ric_send: unknown option %s\n", argv[i]); return 2; }
  }
  if (i >= argc || parse_man(argv[i], &g)) {
    fprintf(stderr, "usage: ric_send [-a ip:port] [-t s] [-c s] [-d] [-v] <maneuver> [metres] [road]\n");
    return 2;
  }
  if (i + 1 < argc) g.distance_m = (uint32_t)atol(argv[i + 1]);
  snprintf(g.road, sizeof g.road, "%s", i + 2 < argc ? argv[i + 2] : "Main Street");
  ric_map(&g, &m);
  printf("maneuver class %s, distance %u.%u (unit %u), road \"%s\"\n", ric_class_name(m.mclass),
         (unsigned)(m.dist_tenths / 10), (unsigned)(m.dist_tenths % 10), m.dist_unit, m.road);

  if (ric_client_connect(&c, ip, port, 3000)) { fprintf(stderr, "ric_send: no connection\n"); return 1; }
  c.on_msg = on_msg;
  printf("connected\n");
  /* the session: repeated every 3 s for up to 60 s (the cluster answers only after its start-up) */
  for (k = 0; k < 20; k++) {
    n = ric_pl_create(c.frame + RIC_HDR, sizeof c.frame - RIC_HDR);
    rc = ric_client_call(&c, RIC_M_CREATE, n, &a, 3000);
    if (rc == 0 && a.len >= 4) break;
    printf("ric_create: %s\n", rc < 0 ? "no answer" : "refused");
  }
  if (k == 20) { ric_client_close(&c); return 1; }
  handle = ric_rd32(a.payload);
  printf("ric_create: handle 0x%x, model list %u bytes:\n      ", (unsigned)handle, (unsigned)(a.full_len - 4));
  hex(a.payload + 4, a.len - 4);
  n = ric_pl_handle(c.frame + RIC_HDR, sizeof c.frame - RIC_HDR, handle);
  rc = ric_client_call(&c, RIC_M_INITIALIZE, n, &a, 3000);
  printf("ric_initialize: %s (code %d)\n", rc == 0 ? "ok" : "failed", rc);
  if (rc != 0) { ric_client_close(&c); return 1; }

  for (p = 0; p < 4; p++) {
    for (k = 0; k < 16; k++) {
      uint16_t method = 0;
      int len = codec->build(codec, parts[p], (unsigned)k, &m, handle, c.frame + RIC_HDR,
                             (unsigned)(sizeof c.frame - RIC_HDR), &method);
      if (len < 0) { printf("%s: codec %s has no layout or code for it, not sent\n", part_name[p], codec->name); break; }
      if (len == 0) break;
      rc = ric_client_call(&c, method, (unsigned)len, &a, 3000);
      printf("%s: method %04x, %d bytes: code %d\n", part_name[p], method, len, rc);
    }
  }
  ric_client_drain(&c, (uint32_t)hold * 1000u);
  if (cancel >= 0) {
    uint16_t method = 0;
    int len = codec->build(codec, RIC_PART_CANCEL, 0, &m, handle, c.frame + RIC_HDR, (unsigned)(sizeof c.frame - RIC_HDR),
                           &method);
    if (len > 0) {
      rc = ric_client_call(&c, method, (unsigned)len, &a, 3000);
      printf("cancel: method %04x, %d bytes: code %d\n", method, len, rc);
    } else {
      n = ric_pl_handle(c.frame + RIC_HDR, sizeof c.frame - RIC_HDR, handle);
      rc = ric_client_call(&c, RIC_M_DISPOSE, n, &a, 3000);
      printf("cancel: no cancel message in codec %s, ric_dispose: code %d\n", codec->name, rc);
    }
    ric_client_drain(&c, (uint32_t)cancel * 1000u);
  }
  if (dispose) {
    n = ric_pl_handle(c.frame + RIC_HDR, sizeof c.frame - RIC_HDR, handle);
    rc = ric_client_call(&c, RIC_M_DISPOSE, n, &a, 3000);
    printf("ric_dispose: code %d\n", rc);
  }
  ric_client_close(&c);
  return 0;
}
