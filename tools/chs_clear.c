/* chs_clear - the helper of docs/ARCHITECTURE.md "Starting and stopping": run
 * by a watcher when the service died with content on screen, it reads the
 * marker file the back ends left (leave_marker) and returns the displays to
 * BMW's own output.
 *
 * This is the computer version: it only prints what it would clear. Real
 * clearing is each back end's job on the unit, later.
 *
 *   chs_clear MARKER_FILE
 */
#include <stdio.h>

int main(int argc, char **argv) {
  FILE *f;
  char line[256];
  int n = 0;
  if (argc != 2) { fprintf(stderr, "usage: chs_clear MARKER_FILE\n"); return 2; }
  f = fopen(argv[1], "r");
  if (!f) { printf("chs_clear: no marker at %s, nothing to clear\n", argv[1]); return 0; }
  while (fgets(line, sizeof line, f)) {
    printf("chs_clear: would clear: %s", line);
    if (line[0] && line[0] != '\n') { n++; }
    {
      size_t l = 0;
      while (line[l]) l++;
      if (l == 0 || line[l - 1] != '\n') putchar('\n');
    }
  }
  fclose(f);
  if (!n) printf("chs_clear: marker %s is empty, nothing to clear\n", argv[1]);
  return 0;
}
