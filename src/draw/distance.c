/* distance.c - chsd_format_distance: the number and unit of the distance field.
 *
 * Moved from src/render/text.c (chs_format_distance; from nbtevo-carplay-advanced src/hud.h splitDistText / splitDist, the maintainer's
 * own work). Integer only, no libc, no division by a variable.
 */
#include "clusterhud_draw.h"
#include "dutil.h"

void chsd_format_distance(const struct chs_guidance *g, char *number, unsigned nsize, char *unit, unsigned usize)
{
  unsigned n = 0, u = 0;
  if (number && nsize)
    number[0] = 0;
  if (unit && usize)
    unit[0] = 0;
  if (!g || g->distance_m == CHS_DIST_NONE) /* no distance at all: both lines blank, never "0 m" */
    return;
  if (g->dist_text[0]) {
    const char *t = g->dist_text;
    static const char *const kU[6] = { "", "m", "km", "ft", "mi", "yd" };
    unsigned i;
    while (*t == ' ')
      t++;
    for (i = 0; t[i] && i < sizeof g->dist_text - 1 && number && n + 1 < nsize; i++)
      number[n++] = t[i];
    if (number && nsize)
      number[n] = 0;
    if (unit && usize && g->dist_unit < 6)
      chsd_put_s(unit, usize, &u, kU[g->dist_unit]);
    return;
  }
  if (!number || !nsize)
    return;
  if (g->distance_m >= 1000u) {
    uint32_t km = g->distance_m / 1000u, tenth = (g->distance_m - km * 1000u) / 100u; /* cut, as the phone's own figures */
    chsd_put_u(number, nsize, &n, km);
    chsd_put_s(number, nsize, &n, ".");
    chsd_put_u(number, nsize, &n, tenth);
    if (unit && usize)
      chsd_put_s(unit, usize, &u, "km");
  } else {
    chsd_put_u(number, nsize, &n, g->distance_m);
    if (unit && usize)
      chsd_put_s(unit, usize, &u, "m");
  }
}
