/* profiles.c - lookup over the family profiles (package H). */
#include "../port/chs_port.h"
#include "profile_internal.h"

static const struct chs_profile *const table[] = {
  &chs_profile_mini_f5x_hud,
  &chs_profile_mini_digital,
  &chs_profile_bmw_6wa,
  &chs_profile_bmw_6wb,
  &chs_profile_bmw_l6bo,
  &chs_profile_g30_mid,
  &chs_profile_g30_high,
  &chs_profile_rr_bo,
  &chs_profile_supra_mid,
  &chs_profile_generic_most,
  &chs_profile_generic_someip,
};

#define CHS_PROFILES (sizeof table / sizeof table[0])

const struct chs_profile *chs_profile_find(const char *family) {
  unsigned i;
  if (!family)
    return NULL;
  for (i = 0; i < CHS_PROFILES; i++)
    if (strcmp(table[i]->family, family) == 0)
      return table[i];
  return NULL;
}

const struct chs_profile *chs_profile_generic(uint8_t transport) {
  if (transport == CHS_TRANSPORT_MOST)
    return &chs_profile_generic_most;
  if (transport == CHS_TRANSPORT_SOMEIP)
    return &chs_profile_generic_someip;
  return NULL;
}

unsigned chs_profile_count(void) {
  return (unsigned)CHS_PROFILES;
}

const struct chs_profile *chs_profile_at(unsigned i) {
  return i < CHS_PROFILES ? table[i] : NULL;
}
