/* null.h - the "null" back end: accepts everything, draws nothing, writes one
 * text line per call to $CHS_SHM_DIR/clusterhud-null.log (docs/ARCHITECTURE.md).
 * Host only (CHS_HOST); on the unit the file compiles to nothing. */
#ifndef CHS_BACKEND_NULL_H
#define CHS_BACKEND_NULL_H

#include "backend.h"

extern const struct chs_backend chs_backend_null;

#endif
