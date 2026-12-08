/* spawn.c - the one place the library starts a process. */
#include "../port/chs_port.h"
#include "spawn.h"

#ifdef CHS_HOST

/* A computer: only when CHS_SVC_BIN names the service executable. The child is not waited for here; chs_spawn_reap() collects it
 * without blocking once it has exited. */
static pid_t g_child;

void chs_spawn_reap(void)
{
  int st;
  if (g_child > 0 && waitpid(g_child, &st, WNOHANG) != 0) g_child = 0; /* collected, or not ours any more */
}

int chs_spawn_service(void)
{
  const char *bin = getenv("CHS_SVC_BIN");
  pid_t p;
  if (!bin || !*bin) return -1;
  p = fork();
  if (p < 0) return -1;
  if (p == 0) {
    int fd;
    setsid();
    fd = open("/dev/null", O_RDONLY);
    if (fd >= 0) { dup2(fd, 0); if (fd > 2) close(fd); }
    execl(bin, bin, (char *)0);
    _exit(127);
  }
  g_child = p;
  return 0;
}

#else

#define CHS_DEFAULT_HOME "/var/opt/hmi/data/rw/clusterhud"

/* The head unit: the way nbtevo-carplay-advanced starts its helpers (rghook.c rg_watch_once, rghook.c:1353-1378, which is
 * known to work in the car): spawnle(P_NOWAITO, "/bin/ksh", "ksh", "-c", <script>, 0, envp) with a script that runs
 *   LD_PRELOAD=<lib> /bin/cat < /dev/null > /dev/null 2>&1
 * P_NOWAITO: the child is not ours to wait for and outlives the app. /bin/cat is only a host process: the preload's
 * constructor runs the service and ends the process (src/svc/main_qnx.c). The environment has PATH only, as there. Static
 * buffer: no heap. The directory goes into the script in single quotes, so a quote in it is refused (the default is used). */
static char g_script[512];

static int put(char *dst, int at, int cap, const char *s)
{
  while (*s && at < cap - 1) dst[at++] = *s++;
  dst[at] = 0;
  return at;
}

int chs_spawn_service(void)
{
  static char *const envp[] = {(char *)"PATH=/bin:/usr/bin:/proc/boot", 0};
  const char *home = getenv("CLUSTERHUD_HOME");
  const char *p;
  int n;

  if (!home || !*home) home = CHS_DEFAULT_HOME;
  for (p = home; *p; p++)
    if (*p == '\'') { home = CHS_DEFAULT_HOME; break; }
  n = put(g_script, 0, (int)sizeof g_script, "CLUSTERHUD_HOME='");
  n = put(g_script, n, (int)sizeof g_script, home);
  n = put(g_script, n, (int)sizeof g_script, "' LD_PRELOAD='");
  n = put(g_script, n, (int)sizeof g_script, home);
  n = put(g_script, n, (int)sizeof g_script, "/libclusterhud-svc.so' /bin/cat < /dev/null > /dev/null 2>&1");
  if (n >= (int)sizeof g_script - 1) return -1; /* cut short: do not run half a command */
  if (spawnle(P_NOWAITO, "/bin/ksh", "ksh", "-c", g_script, (char *)0, envp) == -1) return -1;
  return 0;
}

#endif
