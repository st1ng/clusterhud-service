/* harness.h - what the core tests share: a fake back end that records every
 * call, a test arbiter, raw datagram clients and a clock the test moves.
 * Host only, normal C library. */
#ifndef SVC_TEST_HARNESS_H
#define SVC_TEST_HARNESS_H

#define _POSIX_C_SOURCE 200809L
#define _DARWIN_C_SOURCE 1
#define _DEFAULT_SOURCE 1
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#include "clusterhud.h"
#include "chs_wire.h"
#include "backend.h"
#include "arbiter.h"
#include "core.h"

extern int g_fail, g_checks;
#define CHECK(c) do { g_checks++; if (!(c)) { g_fail++; printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)
#define CHECK_EQ(a, b) do { long long _a = (long long)(a), _b = (long long)(b); g_checks++; \
  if (_a != _b) { g_fail++; printf("  FAIL %s:%d: %s == %s (%lld vs %lld)\n", __FILE__, __LINE__, #a, #b, _a, _b); } } while (0)

/* ---- clock ---- */
extern uint32_t g_T;
uint32_t test_clock(void);

/* ---- fake back end (instances 0 and 1, 1 only when present; 2 has no show_guidance, 3 no show_drawing) ---- */
#define FK_LOG 1024
extern char g_log[FK_LOG][200];
extern int  g_nlog;

struct fake {
  int present;
  struct chs_caps caps;
  int factory[CHS_DISPLAYS];
  int rc_bitmap, rc_guidance, rc_drawing;
  struct chs_limit lim_bitmap, lim_drawing;
  int navi[CHS_DISPLAYS]; /* what navi_here answers (back end 0 only; back end 1 has no navi_here) */
  int probe_final;   /* bitmap_probe returns this at first */
  int probe_measured;/* 1 once the "measurement" is in */
  int ticks, opened, closed;
  int busy;          /* what busy() answers */
  int probe_video;   /* bitmap_info.video the probe reports (0 none, 1 sink, 2 paced bitmaps) */
  const struct chs_env *env;
};
extern struct fake g_fk[4];
extern struct chs_profile g_profile;

void fk_reset(void);
/* installed/allowed/available for every kind in every area of a display */
void fk_display_all(int be, int d);
int  fk_count(const char *needle);           /* log lines containing needle */
int  fk_count_from(int from, const char *needle);
int  fk_find_from(int from, const char *needle); /* index or -1 */

/* The fake's drawing limits (what its area_info reports): picture 100+10*display+area wide, 60 high, 8 polygons of 12 points,
 * filled and concave shapes, text roles ROAD/DISTANCE/UNIT in GUIDANCE and LINE1/LINE2 in SIDE, a distance bar in GUIDANCE. */
#define FK_POLYS 8
#define FK_POINTS 12

/* ---- fake H.264 decoder (stands in for src/render/h264_stub.c, which answers "no decoder") ---- */
extern int g_fk_textonly;    /* 1: every area reports 0 x 0, text lines only */
extern int g_h264_present;   /* chs_h264_open returns a decoder when 1 (set before chs_core_init) */
extern int g_h264_units;     /* units fed to chs_h264_decode */
/* each unit gives back a 100x60 picture whose first pixel is 0x00<first data byte>0000 */

/* ---- test arbiter records its input ---- */
extern struct arb_claim g_claims[ARB_MAX_CLAIMS];
extern unsigned g_nclaims;
extern struct arb_env g_aenv;
/* Forces the arbiter's answer for one display/area (the test arbiter has no covering rules of its own); g_arb_force_on is
 * cleared by setup(). */
extern struct arb_owner g_arb_force[CHS_DISPLAYS][CHS_AREAS];
extern int g_arb_force_on[CHS_DISPLAYS][CHS_AREAS];
const struct arb_claim *claim_of(const char *app, int d, int a);

/* ---- datagram clients ---- */
struct msg { struct chs_hdr h; uint8_t pl[CHS_MAX_DGRAM]; int n; };
struct client {
  int fd;
  uint32_t session, seq;
  char app[16];
  struct msg q[256];
  int nq;
};

extern char g_dir[256];
extern uint16_t g_port;

void setup(void);
void teardown(void);
void cl_open(struct client *c, const char *app);
void cl_close(struct client *c);
void cl_pump(struct client *c);
void cl_pump_wait(struct client *c, int first_ms);
/* sends one datagram (any header) and lets the core handle it */
void cl_send_raw(struct client *c, const void *dg, unsigned n);
uint32_t cl_send(struct client *c, uint16_t type, const void *pl, unsigned n);
/* send with an explicit session number */
uint32_t cl_send_as(struct client *c, uint32_t session, uint16_t type, const void *pl, unsigned n);
/* oldest queued message of that type, removed; 0 if none */
int cl_take(struct client *c, uint16_t type, struct msg *out);
int cl_take_ack(struct client *c, struct chs_m_ack *out); /* 1 if there was one */
int cl_take_event(struct client *c, uint8_t evtype, struct chs_m_event *out);
int cl_has_event(struct client *c, uint8_t evtype);
void cl_clear(struct client *c);
int  cl_hello(struct client *c, const char *app); /* returns 1 and sets session when welcomed */
int  cl_ack(struct client *c, uint16_t type, const void *pl, unsigned n); /* send, return ACK code (99999 none) */
int  cl_claim(struct client *c, int d, int a, int kinds);
int  cl_guidance(struct client *c, int state, uint32_t dist, const char *road);
int  cl_pref_set(struct client *c, const char *key, const char *val);

void step_ms(int ms); /* moves the clock and runs the core in <=500 ms steps; keeps registered clients alive */
void keepalive(struct client *c); /* registers a client for step_ms */
void pump(void);      /* lets the core handle what was just sent */

/* shared files */
void shm_put(const struct client *c, int d, int a, uint32_t frame, const void *data, uint32_t bytes);
/* the same with another magic number in the header */
void shm_put_magic(const struct client *c, int d, int a, uint32_t frame, const void *data, uint32_t bytes, uint32_t magic);
uint32_t shm_taken(const struct client *c, int d, int a);

/* drawings: the file clusterhud-<session>-<d><a>d holds one struct chs_drawing */
void shm_put_draw(const struct client *c, int d, int a, uint32_t frame, const struct chs_drawing *dr);
uint32_t shm_taken_draw(const struct client *c, int d, int a);
/* writes the drawing into the next frame of its file and sends DRAW; returns the ACK code (99999 none), the ACK in *ack */
int cl_draw(struct client *c, int d, int a, const struct chs_drawing *dr, struct chs_m_ack *ack);
int cl_draw_remove(struct client *c, int d, int a);
/* a drawing of n_poly convex polygons of pts_each points each, inside the fake's picture; texts are added with dr_text */
void dr_make(struct chs_drawing *dr, unsigned n_poly, unsigned pts_each);
void dr_text(struct chs_drawing *dr, uint8_t role, const char *text);

#endif
