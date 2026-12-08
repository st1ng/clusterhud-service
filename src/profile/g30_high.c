/* g30_high.c - G-series high cluster (IC_HIGH-BO).
 * Figures from docs/FAMILIES.md, section g30-high. Cluster panel or HUD, never
 * both (either_or on both displays). Video sink: cluster 620x313, HUD 277x160,
 * frame resource 0x02000000 (the surface of the sink). A still picture may go
 * into the sink too ("Common to every family"): MAP takes VIDEO and BITMAP, the
 * nominal box is the sink.
 */
#include "profile_internal.h"

const struct chs_profile chs_profile_g30_high = {
  .family = "g30-high",
  .display = {
    [CHS_DISPLAY_CLUSTER] = {
      .transport = CHS_TRANSPORT_SOMEIP, /* Transport: SOME/IP 0xB006 (30502) + 0xB009 display sink (30503) */
      .most_inst = 0xFF,
      .most_tx = 0xFF,
      .width = 1920,                     /* Displays: cluster 1920x720 */
      .height = 720,
      .either_or = 1,                    /* cluster panel or HUD, never both */
      .near_m_div10 = 30,                /* Near distance 300 m, "Common to every family" */
      .area = {
        [CHS_AREA_GUIDANCE] = { .kinds = CHS_KIND_GUIDANCE },
        /* Video sink 620x313 on the cluster (selection 1). */
        [CHS_AREA_MAP] = {
          .kinds = CHS_KIND_VIDEO | CHS_KIND_BITMAP,
          .bmp = {
            .supported = 1,              /* a still picture into the sink */
            .surface = 0x02000000,       /* Video frame: resource 0x02000000 */
            .nominal = CHS_PROFILE_BOX(0, 0, 620, 313),
            .video = 1,                  /* real video sink */
            .video_w = 620,
            .video_h = 313,
          },
        },
      },
    },
    [CHS_DISPLAY_HUD] = {
      .transport = CHS_TRANSPORT_SOMEIP,
      .most_inst = 0xFF,
      .most_tx = 0xFF,
      .width = 800,                      /* Displays: HUD 800x480 */
      .height = 480,
      .either_or = 1,
      .near_m_div10 = 30,
      .area = {
        [CHS_AREA_GUIDANCE] = { .kinds = CHS_KIND_GUIDANCE },
        /* Video sink 277x160 on the HUD (selection 0). */
        [CHS_AREA_MAP] = {
          .kinds = CHS_KIND_VIDEO | CHS_KIND_BITMAP,
          .bmp = {
            .supported = 1,
            .surface = 0x02000000,
            .nominal = CHS_PROFILE_BOX(0, 0, 277, 160),
            .video = 1,
            .video_w = 277,
            .video_h = 160,
          },
        },
      },
    },
  },
};
