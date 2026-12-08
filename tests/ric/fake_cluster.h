/* fake_cluster.h - a stand-in for the cluster's SOME/IP guidance service
 * (B006) for the someip-ric tests: a TCP server on 127.0.0.1, driven from the
 * test's own loop (fake_step), that records what it receives and answers the
 * way the emulated cluster did (ric_create -> handle 0xC8 + 488 bytes of model
 * list, tests/ric/capture_g30high_session.txt; everything else -> OK). Behaviour switches let a test split the
 * answers into single bytes, answer twice, stay silent, send magic cookies,
 * answer "unknown handle" or drop the connection. */
#ifndef FAKE_CLUSTER_H
#define FAKE_CLUSTER_H

#include <stdint.h>

#define FC_MAX_MSGS 256
#define FC_MAX_PL   700

struct fc_msg { uint16_t service, method, client, session; uint8_t type, iface, rc; uint32_t len; uint8_t pl[FC_MAX_PL]; };

/* What the cluster's navigation widgets would show, worked out from the models the way the firmware's HMI
 * aggregators do (docs/RIC_MODELS.md section 5): the current maneuver of the ManeuverListState (guidance state 2)
 * names a ManeuverDescription, which names the distance, thresholds and coming road list. */
#define FC_MODELS 32
struct fc_model { uint32_t id; uint8_t type, used; };
struct fc_view {
  int      shown;          /* distance-to-maneuver panel on */
  uint8_t  arrow;          /* guiding arrow id of the current description */
  uint8_t  unit;           /* unit code of the distance */
  uint8_t  gstate;         /* guidance state of the ManeuverListState */
  char     dist[8];        /* the distance text (ASCII of the UTF-16) */
  char     road[48];       /* the road text the coming road list names */
  uint32_t ccp_m;          /* CCP distance, whole metres */
};

struct fake_cluster {
  int lfd, cfd;
  uint16_t port;
  /* behaviour */
  int split;        /* answers go out one byte per fake_step */
  int twice;        /* every request answered twice */
  int silent;       /* no answers */
  int cookie;       /* a magic cookie before every answer */
  int unknown_once; /* the next guidance call (method >= 0x0009) gets 0x21 */
  uint32_t handle;
  /* state */
  uint8_t in[8192]; uint32_t in_have;
  uint8_t out[16384]; uint32_t out_have, out_sent;
  int accepted;
  int validate;     /* check guidance messages the way the firmware's deserialisers do and answer their codes */
  int bad;          /* guidance messages that failed validation */
  struct fc_model model[FC_MODELS];
  uint32_t desc_dist, desc_road, desc_state, mls_current, road_text;
  uint8_t  desc_arrow, desc_valid, mls_state, dist_unit;
  char     dist_txt[8], text_txt[48];
  uint32_t text_id;
  uint32_t ccp_m;
  int n;            /* messages received */
  struct fc_msg msg[FC_MAX_MSGS];
};

int  fake_start(struct fake_cluster *f);
void fake_step(struct fake_cluster *f);
void fake_drop(struct fake_cluster *f);  /* closes the current connection */
void fake_stop(struct fake_cluster *f);  /* closes everything, the port refuses from now on */
int  fake_count(const struct fake_cluster *f, uint16_t method);
const struct fc_msg *fake_last(const struct fake_cluster *f, uint16_t method);
/* firmware-like check of one guidance payload (method 0003, 0009, 000A, 000E); returns the answer code (0 OK,
 * 0x09 malformed, 0x21 unknown handle, 0x25 conversion failed, 0x27 id of another type) and updates the models */
uint8_t fake_validate(struct fake_cluster *f, uint16_t method, const uint8_t *pl, uint32_t n);
void fake_view(const struct fake_cluster *f, struct fc_view *v);

#endif
