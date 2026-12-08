#include "../port/chs_port.h"
#include "util.h"

uint32_t chs_mono_ms(void)
{
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (uint32_t)ts.tv_sec * 1000u + (uint32_t)ts.tv_nsec / 1000000u; /* constant divisor: a multiplication */
}
