/* backends_target.c - the back ends compiled into libclusterhud-svc.so for the
 * head unit. The same list as backends_host.c, without null. Names of the
 * objects are fixed here for the packages D, F and G to define. */
#include "backend.h"

extern const struct chs_backend chs_backend_most;
extern const struct chs_backend chs_backend_ric;
extern const struct chs_backend chs_backend_pip;

const struct chs_backend *const chs_backends[] = {
#ifdef CHS_WITH_MOST
  &chs_backend_most,
#endif
#ifdef CHS_WITH_RIC
  &chs_backend_ric,
#endif
#ifdef CHS_WITH_PIP
  &chs_backend_pip,
#endif
  0
};
