/* fake_screen.c - a stand-in for the head unit's libscreen.so.1, built as a shared object by tests/pip/run.sh and loaded by
 * pip_out.c (test build, CHS_PIP_SCREEN_TEST) through CHS_TEST_SCREEN_LIB. It exports the screen_* functions pip_out.c
 * looks up, records every call as text, and keeps two window buffers of a configurable stride, so a test can check the
 * call sequence, the property numbers and the row copy. Control: the fake_screen_* functions (test_pip_screen.c reaches
 * them with dlopen of the same file, which gives the same instance).
 */
#include <errno.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FS_H 480

static struct {
  int ndisp, dw[8], dh[8];
  int stride;
  char fail[64];                       /* the call that fails (errno ENOMEM), "" none */
  char log[16384];
  int ctx, win;                        /* the handles are the addresses of these */
  int disp[8];
  uint8_t *mem[2];
  int back;                            /* the buffer RENDER_BUFFERS gives */
  int posts, visible, zorder;
} F;

static int fs_log(const char *call, const char *fmt, ...)
{
  char line[256];
  size_t n = strlen(F.log);
  va_list ap;
  int k = snprintf(line, sizeof line, "%s", call);
  if (fmt) {
    va_start(ap, fmt);
    vsnprintf(line + k, sizeof line - (size_t)k, fmt, ap);
    va_end(ap);
  }
  if (n + strlen(line) + 2 < sizeof F.log) {
    strcat(F.log, line);
    strcat(F.log, ";");
  }
  if (F.fail[0] && !strcmp(F.fail, call)) {
    errno = ENOMEM;
    return -1;
  }
  return 0;
}

static int two_values(int pname) { return pname == 5 || pname == 35 || pname == 40 || pname == 41 || pname == 42; }

static int disp_index(void *d)
{
  int i;
  for (i = 0; i < 8; i++) if (d == (void *)&F.disp[i]) return i;
  return -1;
}

static int buf_index(void *b)
{
  return b == (void *)&F.mem[0] ? 0 : b == (void *)&F.mem[1] ? 1 : -1;
}

/* ---- control ---- */
void fake_screen_config(int ndisp, const int *w, const int *h, int stride, const char *fail)
{
  int i;
  free(F.mem[0]);
  free(F.mem[1]);
  memset(&F, 0, sizeof F);
  F.ndisp = ndisp;
  for (i = 0; i < ndisp && i < 8; i++) { F.dw[i] = w[i]; F.dh[i] = h[i]; }
  F.stride = stride;
  snprintf(F.fail, sizeof F.fail, "%s", fail ? fail : "");
}
const char *fake_screen_log(void) { return F.log; }
void fake_screen_clear_log(void) { F.log[0] = 0; }
uint8_t *fake_screen_mem(int i) { return F.mem[i]; }
int fake_screen_posts(void) { return F.posts; }
int fake_screen_visible(void) { return F.visible; }
int fake_screen_windows(void) { return F.win; }

/* ---- libscreen ---- */
int screen_create_context(void **ctx, int flags)
{
  if (fs_log("create_context", " %d", flags)) return -1;
  F.ctx = 1;
  *ctx = &F.ctx;
  return 0;
}
int screen_destroy_context(void *ctx)
{
  F.ctx = 0;
  return fs_log("destroy_context", ctx == &F.ctx ? "" : " BAD");
}
int screen_get_context_property_iv(void *ctx, int pname, int *v)
{
  if (fs_log("ctx_get_iv", " %d%s", pname, ctx == &F.ctx ? "" : " BAD")) return -1;
  if (pname == 59) *v = F.ndisp;
  return 0;
}
int screen_get_context_property_pv(void *ctx, int pname, void **v)
{
  int i;
  if (fs_log("ctx_get_pv", " %d%s", pname, ctx == &F.ctx ? "" : " BAD")) return -1;
  if (pname == 60) for (i = 0; i < F.ndisp; i++) v[i] = &F.disp[i];
  return 0;
}
int screen_get_display_property_iv(void *d, int pname, int *v)
{
  int i = disp_index(d);
  if (fs_log("disp_get_iv", " d%d %d", i, pname)) return -1;
  if (pname == 40 && i >= 0) { v[0] = F.dw[i]; v[1] = F.dh[i]; }
  return 0;
}
int screen_create_window(void **win, void *ctx)
{
  if (fs_log("create_window", ctx == &F.ctx ? "" : " BAD")) return -1;
  F.win = 1;
  *win = &F.win;
  return 0;
}
int screen_destroy_window(void *win)
{
  F.win = 0;
  free(F.mem[0]);
  free(F.mem[1]);
  F.mem[0] = F.mem[1] = 0;
  return fs_log("destroy_window", win == &F.win ? "" : " BAD");
}
int screen_set_window_property_iv(void *win, int pname, const int *v)
{
  int r = two_values(pname) ? fs_log("win_set_iv", " %d %d %d%s", pname, v[0], v[1], win == &F.win ? "" : " BAD")
                            : fs_log("win_set_iv", " %d %d%s", pname, v[0], win == &F.win ? "" : " BAD");
  if (r) return r;
  if (pname == 51) F.visible = v[0];
  if (pname == 54) F.zorder = v[0];
  return 0;
}
int screen_set_window_property_pv(void *win, int pname, void **v)
{
  return fs_log("win_set_pv", " %d d%d%s", pname, disp_index(*v), win == &F.win ? "" : " BAD");
}
int screen_set_window_property_cv(void *win, int pname, int len, const char *v)
{
  return fs_log("win_set_cv", " %d %.*s%s", pname, len, v, win == &F.win ? "" : " BAD");
}
int screen_create_window_buffers(void *win, int count)
{
  int i;
  if (fs_log("create_buffers", " %d%s", count, win == &F.win ? "" : " BAD")) return -1;
  for (i = 0; i < 2; i++) {
    F.mem[i] = malloc((size_t)F.stride * FS_H);
    memset(F.mem[i], 0xEE, (size_t)F.stride * FS_H);  /* the padding of each row must stay 0xEE */
  }
  F.back = 0;
  return 0;
}
int screen_get_window_property_pv(void *win, int pname, void **v)
{
  if (fs_log("win_get_pv", " %d%s", pname, win == &F.win ? "" : " BAD")) return -1;
  if (pname == 37) { v[0] = &F.mem[F.back]; v[1] = &F.mem[F.back ^ 1]; }
  return 0;
}
int screen_get_buffer_property_pv(void *b, int pname, void **v)
{
  int i = buf_index(b);
  if (fs_log("buf_get_pv", " b%d %d", i, pname)) return -1;
  if (pname == 34 && i >= 0) *v = F.mem[i];
  return 0;
}
int screen_get_buffer_property_iv(void *b, int pname, int *v)
{
  int i = buf_index(b);
  if (fs_log("buf_get_iv", " b%d %d", i, pname)) return -1;
  if (pname == 44) *v = F.stride;
  return 0;
}
int screen_post_window(void *win, void *b, int count, const int *rects, int flags)
{
  int i = buf_index(b);
  if (fs_log("post", " b%d %d %d,%d,%d,%d %d%s", i, count, rects[0], rects[1], rects[2], rects[3], flags,
             win == &F.win ? "" : " BAD")) return -1;
  F.posts++;
  F.back ^= 1;                         /* the posted one is in front now */
  return 0;
}
