/* text.c - the display's text codings (the distance wording moved to src/draw/distance.c: the service words nothing).
 *
 * Moved and reworked from nbtevo-carplay-advanced src/hud.h (the maintainer's own work): splitDistText / splitDist (:1620), romanSyllable
 * (:1180), textChar and the coding choices of setText (:1262..:1380). Integer only, no libc, no division by a variable.
 */
#include "render.h"
#include "rutil.h"

/* ---- text coding ------------------------------------------------------------------------------------------------------------------ */

/* One Hangul syllable (U+AC00..U+D7A3) in Latin letters (Revised Romanization, syllable by syllable, no sound changes between them),
 * into o (at least 8 bytes); its length. */
static unsigned roman_syllable(uint32_t c, char *o)
{
  static const char *const kL[19] = { "g", "kk", "n", "d", "tt", "r", "m", "b", "pp", "s", "ss", "", "j", "jj", "ch", "k", "t", "p", "h" };
  static const char *const kV[21] = { "a", "ae", "ya", "yae", "eo", "e", "yeo", "ye", "o", "wa", "wae",
                                      "oe", "yo", "u", "wo", "we", "wi", "yu", "eu", "ui", "i" };
  static const char *const kT[28] = { "", "k", "k", "k", "n", "n", "n", "t", "l", "k", "l", "l", "l", "l",
                                      "p", "l", "m", "p", "p", "t", "t", "ng", "t", "t", "k", "t", "p", "t" };
  uint32_t x = c - 0xac00u, l = x / 588u, rest = x - l * 588u, v = rest / 28u, t = rest - v * 28u;
  unsigned n = 0;
  const char *p;
  for (p = kL[l]; *p; p++)
    o[n++] = *p;
  for (p = kV[v]; *p; p++)
    o[n++] = *p;
  for (p = kT[t]; *p; p++)
    o[n++] = *p;
  return n;
}

/* One character of the text for the cluster's font (a code point; 0: left out). Typographic characters that apps put into street names
 * become their plain forms: no-break and other spaces a space, dashes '-', quotes ' and ", the ellipsis '.'; invisible format
 * characters are left out. Outside the BMP, control characters and broken sequences become a space. */
static uint32_t text_char(uint32_t c)
{
  if (c < 0x20 || c == 0x7f || (c >= 0x80 && c < 0xa0) || c > 0xffff)
    return ' ';
  if (c == 0xa0 || (c >= 0x2000 && c <= 0x200a) || c == 0x202f || c == 0x205f || c == 0x3000)
    return ' ';
  if (c == 0xad || (c >= 0x200b && c <= 0x200f) || (c >= 0x202a && c <= 0x202e) || (c >= 0x2060 && c <= 0x2069) || c == 0xfeff)
    return 0;
  if ((c >= 0x2010 && c <= 0x2015) || c == 0x2212)
    return '-';
  if (c == 0x2018 || c == 0x2019 || c == 0x201a || c == 0x2032)
    return '\'';
  if (c == 0x201c || c == 0x201d || c == 0x201e || c == 0xab || c == 0xbb)
    return '"';
  if (c == 0x2026)
    return '.';
  return c;
}

/* Next code point of a UTF-8 string; *s moves on. A broken sequence is one space. 0 at the end. */
static uint32_t next_cp(const uint8_t **s)
{
  const uint8_t *q = *s;
  uint32_t c = *q;
  unsigned more = 0;
  if (!c)
    return 0;
  q++;
  if (c >= 0xf0) {
    c &= 0x07;
    more = 3;
  } else if (c >= 0xe0) {
    c &= 0x0f;
    more = 2;
  } else if (c >= 0xc0) {
    c &= 0x1f;
    more = 1;
  } else if (c >= 0x80)
    c = ' ';
  for (; more && (*q & 0xc0) == 0x80; more--)
    c = c << 6 | (*q++ & 0x3f);
  *s = q;
  return more ? ' ' : c;
}

/* Output cursor: bytes written so far, whether the next character still fits. */
struct enc_out { uint8_t *p; unsigned n, max; int full; };

static void put_bytes(struct enc_out *o, const uint8_t *b, unsigned k)
{
  unsigned i;
  if (o->full)
    return;
  if (o->n + k > o->max) { /* never half a character */
    o->full = 1;
    return;
  }
  for (i = 0; i < k; i++)
    o->p[o->n++] = b[i];
}

/* One character in the display's coding. ISO-8859-15 is nbtevo-carplay-advanced 1.5.2's setText byte for byte: the euro sign is
 * 0xA4, everything up to U+00FF goes out as itself (U+00A4 too), the rest is left out - one space between the parts that are kept,
 * never at the start and never twice, never '?'. */
static void put_char(struct enc_out *o, uint32_t c, uint8_t coding)
{
  uint8_t b[3];
  unsigned k = 0;
  if (coding == 1) {
    if (c == 0x20ac)
      b[k++] = 0xa4;
    else if (c <= 0xff)
      b[k++] = (uint8_t)c;
    else if (o->n > 0 && o->p[o->n - 1] != ' ')
      b[k++] = ' ';
  } else if (coding == 2) {
    if (c < 0x80)
      b[k++] = (uint8_t)c;
    else if (c < 0x800) {
      b[k++] = (uint8_t)(0xc0 | c >> 6);
      b[k++] = (uint8_t)(0x80 | (c & 0x3f));
    } else {
      b[k++] = (uint8_t)(0xe0 | c >> 12);
      b[k++] = (uint8_t)(0x80 | (c >> 6 & 0x3f));
      b[k++] = (uint8_t)(0x80 | (c & 0x3f));
    }
  } else {
    b[k++] = (uint8_t)(c >> 8);
    b[k++] = (uint8_t)c;
  }
  put_bytes(o, b, k);
}

int chs_text_encode2(const char *utf8, uint8_t coding, uint32_t flags, uint8_t *out, unsigned max)
{
  const uint8_t *s = (const uint8_t *)utf8;
  struct enc_out o;
  int wordStart = 1;
  if (!utf8 || !out || !max)
    return 0;
  o.p = out;
  o.n = 0;
  o.max = max;
  o.full = 0;
  for (;;) {
    uint32_t c = next_cp(&s);
    if (!c)
      break;
    c = text_char(c);
    if (!c)
      continue;
    if (c >= 0xac00 && c <= 0xd7a3 && (coding == 1 || (flags & CHS_TEXT_ROMAN))) {
      char syl[8];
      unsigned i, n = roman_syllable(c, syl);
      if (coding == 0 ? o.n + n * 2 > max : o.n + n > max) { /* a syllable goes whole or not at all */
        o.full = 1;
        break;
      }
      for (i = 0; i < n; i++) {
        char ch = syl[i];
        put_char(&o, (uint32_t)(wordStart && i == 0 && ch >= 'a' && ch <= 'z' ? ch - 32 : ch), coding);
      }
      wordStart = 0;
    } else {
      put_char(&o, c, coding);
      wordStart = c == ' ';
    }
    if (o.full)
      break;
  }
  if (coding == 1) /* 1.5.2 trims the spaces at the end */
    while (o.n > 0 && out[o.n - 1] == ' ')
      o.n--;
  return (int)o.n;
}

int chs_text_encode(const char *utf8, uint8_t coding, uint8_t *out, unsigned max)
{
  return chs_text_encode2(utf8, coding, 0, out, max);
}
