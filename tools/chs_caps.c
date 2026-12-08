/* chs_caps - prints what the cluster/HUD service says this car has.
 *
 * Opens a session named "chs-caps", asks chs_caps, chs_area_info and
 * chs_bitmap_probe for every display and area, prints them as text.
 * Exit 0 on success, 1 if the service does not answer within 3 s.
 */
#define _POSIX_C_SOURCE 200809L
#include "clusterhud.h"
#include <stdio.h>
#include <string.h>
#include <time.h>

static const char *DISP[CHS_DISPLAYS] = { "cluster", "hud" };
static const char *AREA[CHS_AREAS] = { "guidance", "side", "map" };
static const char *KIND[6] = { "guidance", 0, 0, "bitmap", "video", "drawing" }; /* bits 1 and 2 were widget and text */
static const char *ROLE[CHS_DRAW_TEXTS] = { "road", "distance", "unit", "line1", "line2", "line3" };
static const char *SRC[4] = { "?", "measured", "profile", "guessed" };
static const char *TRANS[3] = { "none", "most", "someip" };
static const char *PIX[4] = { "?", "argb8888", "argb1555", "abgr8888" };

static void nap(int ms)
{
  struct timespec ts;
  ts.tv_sec = 0; ts.tv_nsec = (long)ms * 1000000L;
  nanosleep(&ts, 0);
}

static unsigned now_ms(void)
{
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (unsigned)ts.tv_sec * 1000u + (unsigned)(ts.tv_nsec / 1000000L);
}

static void kinds(char *out, unsigned set)
{
  int i, n = 0;
  out[0] = 0;
  for (i = 0; i < 6; i++)
    if (KIND[i] && (set & (1u << i))) n += sprintf(out + n, "%s%s", n ? "," : "", KIND[i]);
  if (!n) strcpy(out, "-");
}

/* a palette entry: RRGGBB, or the flag in its top byte (CHS_COLOUR_TRANSPARENT: the index draws nothing, not black) */
static const char *colour_text(uint32_t c, char *buf)
{
  if (c & CHS_COLOUR_TRANSPARENT) return "transp";
  if (c & CHS_COLOUR_UNKNOWN) return "unknown";
  sprintf(buf, "%06X", (unsigned)(c & 0xFFFFFFu));
  return buf;
}

static const char *src(unsigned s) { return s < 4 ? SRC[s] : "?"; }

static void print_caps(const struct chs_caps *k)
{
  int d, a;
  char b1[64], b2[64], b3[64];
  printf("family      %s\n", k->family[0] ? k->family : "(unknown)");
  printf("firmware    %s\n", k->firmware[0] ? k->firmware : "(unknown)");
  printf("generation  %u\n", (unsigned)k->generation);
  printf("night       %s\n", k->night == 255 ? "unknown" : (k->night ? "yes" : "no"));
  for (d = 0; d < CHS_DISPLAYS; d++) {
    const struct chs_display_caps *p = &k->display[d];
    printf("\n%s: installed %u allowed %u available %u, transport %s, most_tx %u%s, panel %ux%u, source %s%s%s\n",
           DISP[d], p->installed, p->allowed, p->available,
           p->transport < 3 ? TRANS[p->transport] : "?", p->most_tx,
           p->most_tx == 0xFF ? " (n/a)" : "", p->width, p->height, src(p->source),
           p->factory ? ", FACTORY output holds it" : "", p->either_or ? ", guidance either-or" : "");
    for (a = 0; a < CHS_AREAS; a++) {
      const struct chs_area_caps *ac = &p->area[a];
      kinds(b1, ac->installed); kinds(b2, ac->allowed); kinds(b3, ac->available);
      printf("  %-8s installed %s | allowed %s | available %s\n", AREA[a], b1, b2, b3);
      printf("           owner %s (level %u)", ac->owner[0] ? ac->owner : "-", ac->owner_level);
      if (ac->shares) {
        int j;
        printf(", shares surface with");
        for (j = 0; j < CHS_AREAS; j++) if (ac->shares & (1u << j)) printf(" %s", AREA[j]);
      }
      printf("\n");
    }
  }
}

static void print_info(const struct chs_area_info *i)
{
  char b1[64], b2[64], b3[64], rl[64];
  int j, n = 0;
  kinds(b1, i->installed); kinds(b2, i->allowed); kinds(b3, i->available);
  rl[0] = 0;
  for (j = 0; j < CHS_DRAW_TEXTS; j++) if (i->text_roles & (1u << j)) n += sprintf(rl + n, "%s%s", n ? "," : "", ROLE[j]);
  if (!n) strcpy(rl, "-");
  printf("    area_info [%s] picture %ux%u, text %u lines x %u chars (roles %s), bar %u, lanes %u\n",
         src(i->source), i->width, i->height, i->text_slots, i->text_chars, rl, i->bar, i->lanes);
  if (i->arrow.w) printf("              BMW's arrow at %d,%d %ux%u\n", i->arrow.x, i->arrow.y, i->arrow.w, i->arrow.h);
  printf("              polygons %u points x %u%s%s%s, refresh %u ms, kinds %s | %s | %s\n",
         i->poly_points, i->poly_count,
         (i->poly_flags & CHS_POLY_FILLED) ? " filled" : "", (i->poly_flags & CHS_POLY_OUTLINE) ? " outline" : "",
         (i->poly_flags & CHS_POLY_CONCAVE) ? " concave" : "", i->refresh_ms, b1, b2, b3);
  if (i->colours) {
    char cb[12];
    printf("              palette index");
    for (j = 0; j < i->colours && j < 12; j++) printf(" %7d", j);
    printf("\n              palette day  ");
    for (j = 0; j < i->colours && j < 12; j++) printf(" %7s", colour_text(i->palette_day[j], cb));
    printf("\n              palette night");
    for (j = 0; j < i->colours && j < 12; j++) printf(" %7s", colour_text(i->palette_night[j], cb));
    printf("\n");
  } else if (i->poly_count) {
    printf("              palette      not known (indexes 0..11 may still be named)\n");
  }
  if (i->poly_count) {
    /* the palette index each tone is drawn in, and its colour where the palette is known */
    static const char *const TONE[3] = { "route", "context", "effect" };
    for (j = 0; j < 3; j++) {
      unsigned dy = i->tone_day[j], nt = i->tone_night[j];
      char cb[12];
      printf("              tone %-7s day %2u", TONE[j], dy);
      if (dy < i->colours) printf(" (%s)", colour_text(i->palette_day[dy], cb));
      printf(", night %2u", nt);
      if (nt < i->colours) printf(" (%s)", colour_text(i->palette_night[nt], cb));
      printf("\n");
    }
  }
}

static void covers(char *out, unsigned set)
{
  int j, n = 0;
  out[0] = 0;
  for (j = 0; j < CHS_AREAS; j++) if (set & (1u << j)) n += sprintf(out + n, "%s%s", n ? "," : "", AREA[j]);
  if (!n) strcpy(out, "nothing");
}

static void print_probe(const struct chs_bitmap_info *p)
{
  char c1[48], c2[48], fm[48];
  if (!p->supported) { printf("    bitmap: not supported here\n"); return; }
  covers(c1, p->nominal_covers); covers(c2, p->extended_covers);
  snprintf(fm, sizeof fm, "%s", p->native_format < 4 ? PIX[p->native_format] : "?");
  printf("    bitmap [%s] native %s, colours %u, transparency %u, replaces %u, slots %u, most_tx %u%s\n",
         src(p->source), fm, p->colours, p->transparency, p->replaces, p->slots, p->most_tx, p->most_tx == 0xFF ? " (n/a)" : "");
  printf("      nominal  %ux%u at 0,0 covers %s\n", p->nominal.w, p->nominal.h, c1);
  printf("      origin   x %d..%d, y %d..%d\n", p->x_min, p->x_max, p->y_min, p->y_max);
  printf("      extended %ux%u at %d,%d covers %s\n", p->extended.w, p->extended.h, p->extended.x, p->extended.y, c2);
  printf("      limits   segment %u bytes, picture %u bytes, %u calls, %u ms per picture\n",
         (unsigned)p->max_segment_bytes, (unsigned)p->max_picture_bytes, p->calls_per_picture, p->ms_per_picture);
  if (p->video) {
    int j, n = 0;
    char cd[48];
    static const char *CN[4] = { "?", "h264-annexb", "h264-avcc", "raw-bgra" };
    cd[0] = 0;
    for (j = 1; j < 4; j++) if (p->video_codecs & (1u << j)) n += sprintf(cd + n, "%s%s", n ? "," : "", CN[j]);
    printf("      video    %s, %ux%u, codecs %s, %s\n", p->video == 1 ? "real sink" : "as paced bitmaps",
           p->video_w, p->video_h, n ? cd : "-", p->video_decode ? "service decodes" : "send raw frames");
  } else {
    printf("      video    none\n");
  }
}

int main(void)
{
  chs_t *c = chs_open("chs-caps", CHS_ABI);
  struct chs_caps caps;
  struct chs_area_info ai[CHS_DISPLAYS][CHS_AREAS];
  struct chs_bitmap_info bi[CHS_DISPLAYS][CHS_AREAS];
  int d, a, have_caps = 0, have_ai[CHS_DISPLAYS][CHS_AREAS], have_bi[CHS_DISPLAYS][CHS_AREAS], done = 0;
  unsigned t0 = now_ms(), t_done = 0;

  if (!c) { fprintf(stderr, "chs_caps: cannot open a session\n"); return 1; }
  memset(have_ai, 0, sizeof have_ai);
  memset(have_bi, 0, sizeof have_bi);
  while (now_ms() - t0 < 3000u && !done) {
    struct chs_event ev;
    chs_poll(c, &ev);
    if (!have_caps && chs_caps(c, &caps) == CHS_OK) have_caps = 1;
    for (d = 0; d < CHS_DISPLAYS; d++)
      for (a = 0; a < CHS_AREAS; a++) {
        if (!have_ai[d][a] && chs_area_info(c, (uint8_t)d, (uint8_t)a, &ai[d][a]) == CHS_OK) have_ai[d][a] = 1;
        if (!have_bi[d][a] && chs_bitmap_probe(c, (uint8_t)d, (uint8_t)a, &bi[d][a]) == CHS_OK) have_bi[d][a] = 1;
      }
    done = have_caps;
    for (d = 0; d < CHS_DISPLAYS; d++)
      for (a = 0; a < CHS_AREAS; a++) if (!have_ai[d][a] || !have_bi[d][a]) done = 0;
    if (!done) nap(20);
  }
  if (!have_caps) {
    fprintf(stderr, "chs_caps: the cluster/HUD service did not answer within 3 s\n");
    chs_close(c);
    return 1;
  }
  /* a measured probe may follow the profile one: give it a moment */
  t_done = now_ms();
  while (now_ms() - t_done < 400u) {
    chs_poll(c, 0);
    for (d = 0; d < CHS_DISPLAYS; d++)
      for (a = 0; a < CHS_AREAS; a++)
        if (have_bi[d][a]) chs_bitmap_probe(c, (uint8_t)d, (uint8_t)a, &bi[d][a]);
    nap(20);
  }
  print_caps(&caps);
  for (d = 0; d < CHS_DISPLAYS; d++) {
    printf("\n== %s ==\n", DISP[d]);
    for (a = 0; a < CHS_AREAS; a++) {
      printf("  %s\n", AREA[a]);
      if (have_ai[d][a]) print_info(&ai[d][a]); else printf("    area_info: no answer\n");
      if (have_bi[d][a]) print_probe(&bi[d][a]); else printf("    bitmap: no answer\n");
    }
  }
  chs_close(c);
  return 0;
}
