/* ric_factory.h - "is BMW's own navigation guiding now?" for the SOME/IP
 * guidance back end, behind a small interface so the source can be swapped.
 *
 * On this transport the head unit's own navigation (NavNBTEvoController's
 * RIC client: it holds "BMW.IC.Guidance" / "ICGuidanceControl") is another client of the same cluster
 * service and, as far as the documents tell, of the same guidance instance
 * (handle 0xC8). The documents give no event or field by which the cluster
 * tells one client that another one guides (event 8002 of B006 exists, its
 * layout is not described). So the default source is a flag file that a
 * watcher of the head unit's own route start/stop writes:
 *
 *   $CHS_SHM_DIR/clusterhud-ric-factory  (default /dev/shmem/...)
 *     absent, empty or "0"   BMW's navigation is not guiding
 *     "cluster" / "hud"      it holds that display
 *     "both", "route", "1"   it guides (both displays: the cluster decides where it draws)
 *
 * The back end also feeds what it sees on the session (ric_factory_note):
 * today only logged, because no document says what those signs mean.
 */
#ifndef RIC_FACTORY_H
#define RIC_FACTORY_H

#include <stdint.h>

#define RIC_FACTORY_POLL_MS 250u

/* signs the session gives (ric_factory_note) */
#define RIC_NOTE_HANDLE_LOST  1 /* a guidance call was answered "unknown handle" while our session was open */
#define RIC_NOTE_EVENT_8002   2 /* the cluster sent event 8002 of B006 */

struct ric_factory_src {
  const char *name;
  void    (*start)(void);
  /* displays held by BMW's own output now, as bits (1 << CHS_DISPLAY_*) */
  uint8_t (*poll)(uint32_t now_ms);
  void    (*note)(int what, uint32_t now_ms);
};

extern const struct ric_factory_src ric_factory_file;

/* parses a display list as the flag file holds it */
uint8_t ric_factory_parse(const char *s, unsigned n);

#endif
