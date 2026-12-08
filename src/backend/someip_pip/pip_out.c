/* pip_out.c - the frame outputs of the picture-in-picture back end (see pip_out.h).
 *
 * Head unit (what the firmware does, docs/PIP_MODELS.md section 6): the head unit's graphics configuration
 * (/lib/graphics/omap5430_ES2_0/graphics-*.conf, started by /bin/start_screen.sh) gives QNX Screen two displays:
 * display 1 the central display (1280x480 ... 1920x720 by coding) and display 2, always 800 x 480 @ 60 on the head
 * unit (hostname hu-omap), framebuffer class "framebuffer2" on pipeline 2. 800x480 is the frame the cluster's
 * capture takes. The navigation (NavNBTEvoController: "PiPComICHUD", "setPIPElementForICHUD") has its map drawn
 * for the cluster through the layer manager. Writing our own frames would need: a Screen context, a window on
 * display 2 above the navigation's (screen_create_context, screen_create_window, screen_set_window_property_iv/pv
 * for SCREEN_PROPERTY_DISPLAY / FORMAT / USAGE / BUFFER_SIZE / ZORDER, screen_create_window_buffers,
 * screen_get_window_property_pv(SCREEN_PROPERTY_RENDER_BUFFERS), screen_get_buffer_property_pv(POINTER / STRIDE),
 * screen_post_window) from libscreen.so.1 by dlsym. The function names are exports of libscreen.so.1 on the unit,
 * but none of the SCREEN_PROPERTY_* / SCREEN_FORMAT_* / SCREEN_USAGE_* numbers is verified (docs/BUILD_RULES.md
 * rule 10 asks for that), nor which window order wins over the navigation's PiP layer, nor whether the link
 * carries display 2 when the navigation does not drive it. So the target output is a stub: installed, not
 * available, and it says so. Setting CHS_PIP_VIDEO still works on both builds (frames over UDP).
 */
#include "../../port/chs_port.h"
#include "../someip_ric/ric_sock.h"
#include "pip.h"
#include "pip_out.h"

static struct {
  int fd;
  uint32_t ip;
  uint16_t port;
  uint8_t  open;
  const uint8_t *frame;
  uint32_t no, off;
  uint8_t  dgram[16 + PIP_OUT_PIECE];
} O = { -1, 0, 0, 0, 0, 0, 0, { 0 } };

static void pout_scopy(char *d, unsigned cap, const char *s)
{
  unsigned i = 0;
  if (!cap) return;
  while (s[i] && i + 1 < cap) { d[i] = s[i]; i++; }
  d[i] = 0;
}

static void pout_be32(uint8_t *p, uint32_t v)
{
  p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v;
}

int pip_out_open(char *name, unsigned name_cap, char *why, unsigned why_cap)
{
  const char *a = getenv("CHS_PIP_VIDEO");
  pip_out_close();
  if (a && *a) {
    pout_scopy(name, name_cap, "udp");
    if (ric_parse_addr(a, &O.ip, &O.port) != 0) {
      pout_scopy(why, why_cap, "CHS_PIP_VIDEO is not a.b.c.d:port");
      return 0;
    }
    O.fd = ric_udp_open();
    if (O.fd < 0) {
      pout_scopy(why, why_cap, "no UDP socket");
      return 0;
    }
    O.open = 1;
    pout_scopy(why, why_cap, "");
    return 1;
  }
  pout_scopy(name, name_cap, "screen");
#ifdef CHS_HOST
  pout_scopy(why, why_cap, "no video output: set CHS_PIP_VIDEO=ip:port (an emulator's video port)");
#else
  pout_scopy(why, why_cap, "head-unit output not implemented: QNX Screen window on display 2, constants unverified");
#endif
  return 0;
}

void pip_out_close(void)
{
  if (O.fd >= 0) ric_tcp_close(O.fd); /* a plain close() */
  O.fd = -1;
  O.open = 0;
  O.frame = 0;
}

int pip_out_begin(const uint8_t *frame, uint32_t frame_no)
{
  if (!O.open || O.frame) return -1;
  O.frame = frame;
  O.no = frame_no;
  O.off = 0;
  pip_out_pump();
  return 0;
}

void pip_out_pump(void)
{
  unsigned k;
  if (!O.open || !O.frame) return;
  for (k = 0; k < PIP_OUT_PIECES && O.off < PIP_FRAME_BYTES; k++) {
    uint32_t n = PIP_FRAME_BYTES - O.off;
    int r;
    if (n > PIP_OUT_PIECE) n = PIP_OUT_PIECE;
    pout_be32(O.dgram, PIP_FRAME_W);
    pout_be32(O.dgram + 4, PIP_FRAME_H);
    pout_be32(O.dgram + 8, O.no);
    pout_be32(O.dgram + 12, O.off);
    memcpy(O.dgram + 16, O.frame + O.off, n);
    r = ric_udp_send(O.fd, O.ip, O.port, O.dgram, 16u + n);
    if (r == 0) return;               /* the socket is full: the rest next time */
    if (r < 0) break;                 /* nobody listens (yet): this frame is given up */
    O.off += n;
  }
  if (k < PIP_OUT_PIECES || O.off >= PIP_FRAME_BYTES) O.frame = 0;
}

int pip_out_busy(void) { return O.frame != 0; }
