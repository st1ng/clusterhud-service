/* chs_udiv and the small string helpers, against the C operators. */
#include <stdio.h>
#include <string.h>
#include "util.h"

int main(void)
{
  uint32_t v[] = {0, 1, 2, 3, 7, 10, 255, 1000, 65535, 65536, 0x7FFFFFFF, 0x80000000u, 0xFFFFFFFEu, 0xFFFFFFFFu, 123456789};
  unsigned i, j, fail = 0;
  char b[16];
  for (i = 0; i < sizeof v / sizeof v[0]; i++)
    for (j = 0; j < sizeof v / sizeof v[0]; j++) {
      if (v[j] == 0) {
        if (chs_udiv(v[i], 0) != 0xFFFFFFFFu) fail++;
        continue;
      }
      if (chs_udiv(v[i], v[j]) != v[i] / v[j] || chs_umod(v[i], v[j]) != v[i] % v[j]) {
        printf("FAIL udiv %u / %u\n", v[i], v[j]);
        fail++;
      }
    }
  chs_hex8(b, 0xBEEF01u);
  if (strcmp(b, "00beef01")) fail++;
  chs_dec(b, 4000000000u);
  if (strcmp(b, "4000000000")) fail++;
  chs_dec(b, 0);
  if (strcmp(b, "0")) fail++;
  if (chs_scopy(b, "abcdefghijklmnopqrstuvwxyz", 6) != 5 || strcmp(b, "abcde")) fail++;
  if (chs_since(5, 0xFFFFFFFFu) != 6) fail++;
  printf("svc util: %u failed\n", fail);
  return fail ? 1 : 0;
}
