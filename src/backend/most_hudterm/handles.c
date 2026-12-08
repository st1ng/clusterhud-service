/* handles.c - which HUDTerminal instance is which (moved from nbtevo-carplay-advanced src/hudhandles.h).
 *
 * The cluster gives out the handles: at start the navigation creates its instances (200 CreateInstance, answer [index u16][handle
 * u16]) and puts them into frames (22B FrameAddItem, answer [frame u16][item u16][u8][kind u16]). The handle numbers are the
 * cluster's choice, so they differ between clusters (the F25 X3's texts are on 0x0C/0x12/0x0F, issue #9; the F54's on 2/3/4); what
 * an instance is shows in the kind the navigation adds it with (MINI F54, car log of 2026-11-13: 22 creations, frames 01, 0B and 10):
 *     kind 4  a picture: the first two of a frame are the guiding icon's two buffers (then decreasing arrow, lane guidance)
 *     kind 3  the street text      kind 5  the distance text      kind 2  the unit text      kind 6  the bargraph
 * The navigation has two families of layouts, chosen by the cluster: frames 1-3 (the F54, the F-series mid clusters, the 6WB) and
 * frames 11-13 (the full-display clusters). In 1-3 the pictures are added before the texts and the first two are the guiding icon;
 * in 11-13 the texts come first and the guiding icon is the fifth and sixth picture. The 11-13 reading was NOT tried in a car.
 * The first frame the navigation fills is the one drawn in.
 */
#include "most_int.h"

static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] << 8 | p[1]); }

void most_learner_reset(struct most_learner *L)
{
  uint8_t known = L->text_first_known;
  memset(L, 0, sizeof *L);
  L->text_first_known = known;
  L->text_first = known;
}

/* a CreateInstance answer: index 1 = the navigation sets everything up again (a cluster or head unit restart) */
void most_learner_created(struct most_learner *L, const uint8_t *d, uint32_t n)
{
  if (n >= 4 && rd16(d) == 1) most_learner_reset(L);
}

static int complete(const struct most_learner *L)
{
  return L->m.frame && L->m.street && L->m.dist && L->m.unit && L->m.bufA && L->m.bufB;
}

/* a FrameAddItem answer; 1 exactly once: the map is complete now (the bargraph, added last, may still follow) */
int most_learner_added(struct most_learner *L, const uint8_t *d, uint32_t n)
{
  uint16_t f, item, kind;
  if (n < 7) return 0;
  f = rd16(d);
  item = rd16(d + 2);
  kind = rd16(d + 5);
  if (!f || !item) return 0;
  if (!L->have) {
    L->m.frame = f;
    L->have = 1;
  }
  if (f != L->m.frame) return 0; /* the other layouts' frames */
  switch (kind) {
  case 4: {
    uint8_t a = L->text_first ? 4 : 0; /* which pictures are the guiding icon's two buffers */
    if (L->pics == a)
      L->m.bufA = item;
    else if (L->pics == a + 1)
      L->m.bufB = item;
    if (L->pics < 255) L->pics++;
    break;
  }
  case 3:
    if (!L->pics) L->text_first = 1;
    if (!L->m.street) L->m.street = item;
    break;
  case 5:
    if (!L->pics) L->text_first = 1;
    if (!L->m.dist) L->m.dist = item;
    break;
  case 2:
    if (!L->pics) L->text_first = 1;
    if (!L->m.unit) L->m.unit = item;
    break;
  case 6:
    if (!L->m.bar) L->m.bar = item;
    break;
  }
  if (!L->done && complete(L)) {
    L->done = 1;
    return 1;
  }
  return 0;
}

/* "frame street dist unit bufA bufB bar" in decimal, the format hud.h kept (hud_handles) */
unsigned most_map_format(const struct most_map *m, char *o, unsigned cap)
{
  const uint16_t v[7] = { m->frame, m->street, m->dist, m->unit, m->bufA, m->bufB, m->bar };
  unsigned k = 0, i;
  for (i = 0; i < 7; i++) {
    char t[12];
    unsigned n = chs_dec(t, v[i]), j;
    if (k + n + 2 > cap) return 0;
    for (j = 0; j < n; j++) o[k++] = t[j];
    o[k++] = i == 6 ? '\n' : ' ';
  }
  o[k] = 0;
  return k;
}

/* the file's text (also written by hand): six or seven numbers, decimal or 0x hex; the six must be non-zero and different */
int most_map_parse(const char *s, struct most_map *m)
{
  uint16_t v[7];
  unsigned k = 0, i, j;
  const char *q = s;
  while (*q && k < 7) {
    if (*q >= '0' && *q <= '9') {
      uint32_t x = 0;
      if (q[0] == '0' && (q[1] == 'x' || q[1] == 'X')) {
        for (q += 2;; q++) {
          int h = *q >= '0' && *q <= '9' ? *q - '0' : *q >= 'a' && *q <= 'f' ? *q - 'a' + 10 : *q >= 'A' && *q <= 'F' ? *q - 'A' + 10 : -1;
          if (h < 0) break;
          x = x << 4 | (uint32_t)h;
          if (x > 0xffff) return 0;
        }
      } else {
        while (*q >= '0' && *q <= '9') {
          x = x * 10 + (uint32_t)(*q++ - '0');
          if (x > 0xffff) return 0;
        }
      }
      v[k++] = (uint16_t)x;
    } else {
      q++;
    }
  }
  if (k < 6) return 0;
  for (i = 0; i < 6; i++)
    if (!v[i]) return 0;
  for (i = 0; i < 6; i++)
    for (j = i + 1; j < 6; j++)
      if (v[i] == v[j]) return 0;
  m->frame = v[0];
  m->street = v[1];
  m->dist = v[2];
  m->unit = v[3];
  m->bufA = v[4];
  m->bufB = v[5];
  m->bar = k > 6 ? v[6] : 0;
  return 1;
}

/* Before any set-up is seen: the profile's handles (docs/FAMILIES.md rows; most_handles picks the profile, the 6WA's for a family
 * that has none, as 1.5.2 started with 1..6 before any set-up). No bar: 1.5.2 hides a bar only when a set-up named it, so the
 * profile's bar handles are not hidden by default (CHS_QUIRK_NO_BAR holds anyway: no bar is ever set, only hidden). */
void most_map_defaults(struct most_map *m, const struct chs_profile_handles *h)
{
  memset(m, 0, sizeof *m);
  if (!h) return;
  m->frame = h->frame;
  m->street = h->street;
  m->dist = h->dist;
  m->unit = h->unit;
  m->bufA = h->buf_a;
  m->bufB = h->buf_b;
}

int most_map_same(const struct most_map *a, const struct most_map *b)
{
  return a->frame == b->frame && a->street == b->street && a->dist == b->dist && a->unit == b->unit && a->bufA == b->bufA &&
         a->bufB == b->bufB && a->bar == b->bar;
}

/* Frame 3, its junction view and its two texts, all from the profile (mini-f5x-hud, bmw-6wa, bmw-6wb rows of FAMILIES.md). A family
 * whose profile lacks them (generic-most, bmw-l6bo) takes the 6WB's when the learnt map uses its numbering (frame 0x17..0x25: the
 * wide map), else the 6WA's, which are the F54's. */
void most_names_of(const struct most_map *m, const struct chs_profile_handles *h, struct most_names *n)
{
  struct chs_profile_names pn;
  chs_profile_names_of(m->frame, h, &pn); /* shared with the profile's own description (src/profile/profile_area.c) */
  n->frame3 = pn.frame3;
  n->jv[0] = pn.jv[0];
  n->jv[1] = pn.jv[1];
  n->side[0] = pn.side[0];
  n->side[1] = pn.side[1];
}

uint32_t most_hash(const uint8_t *d, uint32_t n)
{
  uint32_t h = 2166136261u, i;
  for (i = 0; i < n; i++) h = (h ^ d[i]) * 16777619u;
  return h;
}
