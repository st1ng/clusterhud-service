/* ric_wire.h - SOME/IP framing and the documented RIC guidance calls.
 *
 * Protocol sources (written for clusterhud from these only):
 *   HMIEmu docs/SOMEIP.md sections 3-4 (service B006, method ids, string form), MINIHU docs/
 *   CLUSTER_SOMEIP_IDS.md (method ids of B006), HMIEmu hmiemu/ports/someip_gate.py (header fields of a request,
 *   the magic cookie a TCP peer may send), the SOME/IP specification's public header layout, the head unit's
 *   NavNBTEvoController (the ric_create strings) and the cluster firmware and captures of docs/RIC_MODELS.md
 *   (answer codes, the handle).
 *
 * Header (16 bytes, big endian): service u16 | method u16 | length u32 (bytes after this field) | client u16 |
 * session u16 | protocol version u8 (1) | interface version u8 | message type u8 | return code u8.
 */
#ifndef RIC_WIRE_H
#define RIC_WIRE_H

#include <stdint.h>

#define RIC_SVC_GUIDANCE  0xB006u /* RICServiceGuidance, 160.48.199.96:30502 TCP and UDP, instance 1, version 1.4 */
#define RIC_IFACE_VERSION 1u      /* major version of B006 (1.4) */
#define RIC_PROTO_VERSION 1u
#define RIC_CLIENT_ID     0x4348u /* ours ("CH"); the cluster does not check it (someip_gate.py uses its own too) */

/* B006 methods (SOMEIP.md section 3, CLUSTER_SOMEIP_IDS.md; 000A named by docs/RIC_MODELS.md) */
#define RIC_M_CREATE        0x0001u /* ric_create */
#define RIC_M_CHECK_RES     0x0002u /* ric_checkResource */
#define RIC_M_SET_RES       0x0003u /* ric_setResource */
#define RIC_M_INITIALIZE    0x0004u /* ric_initialize */
#define RIC_M_DISPOSE       0x0007u /* ric_dispose */
#define RIC_M_MAN_CTRL      0x0009u /* ric_setManeuverCtrlData */
#define RIC_M_000A          0x000Au /* setManeuverData (docs/RIC_MODELS.md section 2) */
#define RIC_M_GUIDING       0x000Bu /* ric_setGuidingData */
#define RIC_M_MAN_LIST      0x000Cu /* ric_setManeuverListData */
#define RIC_M_NAVI_INFO     0x000Du /* ric_setNaviInfoEventData */
#define RIC_M_ROAD          0x000Eu /* ric_setRoadData */
#define RIC_M_LANE          0x0010u /* ric_setLaneGuidingData */
#define RIC_EV_8002         0x8002u /* event of B006, layout not documented */

/* message types */
#define RIC_T_REQUEST       0x00u
#define RIC_T_REQUEST_NORET 0x01u
#define RIC_T_NOTIFICATION  0x02u
#define RIC_T_RESPONSE      0x80u
#define RIC_T_ERROR         0x81u

/* return codes seen from the cluster (docs/RIC_MODELS.md: firmware deserialisers and experiments) */
#define RIC_RC_OK             0x00u
#define RIC_RC_NOT_OK         0x01u
#define RIC_RC_WRONG_VERSION  0x08u
#define RIC_RC_MALFORMED      0x09u
#define RIC_RC_UNKNOWN_HANDLE 0x21u
#define RIC_RC_REFUSED        0x22u

#define RIC_HDR 16u
#define RIC_HANDLE_FAMILY 0xC8u /* the handle every cluster answered ric_create with (FAMILIES.md; capture in
                                 * tests/ric/capture_g30high_session.txt) */

struct ric_msg {
  uint16_t service, method, client, session;
  uint8_t  proto, iface, type, rc;
  uint32_t len;            /* payload bytes */
  const uint8_t *payload;  /* points into the receive buffer: valid until the next ric_rx_* call */
  uint32_t full_len;       /* payload bytes on the wire (more than len when a long message was cut) */
};

/* ---- byte helpers ---- */
static inline void ric_be16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; }
static inline void ric_be32(uint8_t *p, uint32_t v)
{
  p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v;
}
static inline uint32_t ric_rd16(const uint8_t *p) { return ((uint32_t)p[0] << 8) | p[1]; }
static inline uint32_t ric_rd32(const uint8_t *p)
{
  return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

/* Writes a full message (header + payload) into out. Returns its length, or 0 if cap is too small. */
unsigned ric_frame(uint8_t *out, unsigned cap, uint16_t method, uint16_t session, uint8_t type,
                   const uint8_t *payload, unsigned n);

/* A RIC string: u32 length | FEFF | UTF-16BE | 0000, the length counting the byte-order mark and the terminator.
 * From UTF-8 (bad bytes become U+FFFD, characters above U+FFFF a surrogate pair). At most max_chars UTF-16 units.
 * Returns the bytes written, 0 if cap is too small. */
unsigned ric_string(uint8_t *out, unsigned cap, const char *utf8, unsigned max_chars);

/* Payloads of the documented calls. Each returns its length, 0 if cap is too small. */
unsigned ric_pl_create(uint8_t *out, unsigned cap);          /* "BMW.IC.Guidance", "ICGuidanceControl", "", 3, 3, 1 */
unsigned ric_pl_handle(uint8_t *out, unsigned cap, uint32_t handle); /* ric_initialize, ric_dispose */

/* ---- receive side: TCP stream -> messages ---- */
#define RIC_RX_MAX 1024u /* the longest answer documented is ric_create's: 16 + 4 + 488 bytes */

struct ric_rx {
  uint8_t  buf[RIC_RX_MAX];
  uint32_t have;    /* bytes in buf */
  uint32_t skip;    /* bytes of a too long message still to drop */
  uint32_t drop;    /* bytes of the message last delivered, removed at the next call */
  uint32_t cookies; /* magic cookies skipped */
  uint8_t  bad;     /* not SOME/IP: the connection must be dropped */
  uint8_t  pad[3];
};

void ric_rx_reset(struct ric_rx *rx);
/* Room for the next read: where to put bytes and how many fit. */
uint8_t *ric_rx_space(struct ric_rx *rx, unsigned *n);
/* n bytes were put at ric_rx_space(). */
void ric_rx_commit(struct ric_rx *rx, unsigned n);
/* Next complete message: 1 with *m filled, 0 when none is complete (or the stream is bad: see rx->bad).
 * A message longer than RIC_RX_MAX is delivered cut to what fits (m->len < m->full_len) and the rest dropped. */
int ric_rx_next(struct ric_rx *rx, struct ric_msg *m);

#endif
