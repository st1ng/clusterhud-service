/* pip_out.h - where the picture-in-picture frames go: the video link into the cluster.
 *
 * In the car the cluster captures the head unit's second video output (800x480, docs/PIP_MODELS.md section 6).
 * Two outputs exist behind this interface:
 *   udp     CHS_PIP_VIDEO=a.b.c.d:port - an emulator's video port (HMIEmu docs/INTERFACE.md): each datagram is
 *           BE u32 width, height, frame number, byte offset, then at most 8192 bytes of BGRA. Host and target.
 *   screen  the head unit's own output: NOT IMPLEMENTED. pip_out_open() reports it installed but not available and
 *           says what is missing (a QNX Screen window on display 2; see pip_out.c).
 * Non-blocking: a frame goes out in pieces from pip_out_pump(), PIP_OUT_PIECES datagrams per call.
 */
#ifndef PIP_OUT_H
#define PIP_OUT_H

#include <stdint.h>

#define PIP_OUT_PIECE  8192u
#define PIP_OUT_PIECES 64u

/* 1 available, 0 installed but not available (why says why), -1 no output at all. */
int  pip_out_open(char *name, unsigned name_cap, char *why, unsigned why_cap);
void pip_out_close(void);
/* Starts sending frame (PIP_FRAME_BYTES, row by row, 800 wide); the buffer must stay untouched until pip_out_busy()
 * is 0. 0 started, -1 not available or still sending the previous one. */
int  pip_out_begin(const uint8_t *frame, uint32_t frame_no);
/* Sends the next pieces. */
void pip_out_pump(void);
int  pip_out_busy(void);

#endif
