/* h264_stub.c - the video decoder is an optional module (CHS_WITH_H264, a later package vendors OpenH264). Without it these answer
 * "no decoder": the open call returns NULL, a decode call -1. */
#include "render.h"

#ifndef CHS_WITH_H264

struct chs_h264 *chs_h264_open(void)
{
  return 0;
}

int chs_h264_decode(struct chs_h264 *d, const struct chs_video *unit, const uint8_t *data, struct chs_picture *out)
{
  (void)d;
  (void)unit;
  (void)data;
  (void)out;
  return -1;
}

void chs_h264_close(struct chs_h264 *d)
{
  (void)d;
}

#endif
