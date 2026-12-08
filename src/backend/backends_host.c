/* backends_host.c - the back ends compiled into the computer build.
 *
 * With none of CHS_WITH_* defined the list is just "null", so every host test
 * runs against it. As a real back end arrives, build with the matching define
 * (make WITH="most ric pip"); the null back end then leaves the list, because
 * two back ends answering for the same display would fight over it - unless NULL=1 (CHS_WITH_NULL) keeps it in. */
#include "backend.h"
#include "null/null.h"

#ifdef CHS_WITH_MOST
extern const struct chs_backend chs_backend_most;
#endif
#ifdef CHS_WITH_RIC
extern const struct chs_backend chs_backend_ric;
#endif
#ifdef CHS_WITH_PIP
extern const struct chs_backend chs_backend_pip;
#endif

const struct chs_backend *const chs_backends[] = {
  /* ---- real back ends are added here, each under its own #ifdef ---- */
#ifdef CHS_WITH_MOST
  &chs_backend_most,
#endif
#ifdef CHS_WITH_RIC
  &chs_backend_ric,
#endif
#ifdef CHS_WITH_PIP
  &chs_backend_pip,
#endif
  /* ---- end of the real back ends ---- */
#if (!defined(CHS_WITH_MOST) && !defined(CHS_WITH_RIC) && !defined(CHS_WITH_PIP)) || defined(CHS_WITH_NULL)
  &chs_backend_null,
#endif
  0
};
