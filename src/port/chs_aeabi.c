/* chs_aeabi.c - the EABI block-copy helpers clang emits for struct copies and small memcpy/memset calls. QNX's libc.so.3 does not
 * export them (docs/BUILD_RULES.md rule 4), so every shared object carries hidden copies, as nbtevo-carplay-advanced does
 * (src/rghud.cpp:30-49). Linked ONCE into each of libclusterhud.so and libclusterhud-svc.so (build.sh does it).
 * __aeabi_memset has the AEABI argument order (pointer, size, value), not memset's. The target is built with -ffreestanding, so
 * the memcpy/memset calls below are real libc calls and cannot turn back into these functions. */
#ifndef CHS_HOST
#include "chs_port.h"

#define HID __attribute__((visibility("hidden")))

HID void __aeabi_memcpy8(void *d, const void *s, size_t n) { memcpy(d, s, n); }
HID void __aeabi_memcpy4(void *d, const void *s, size_t n) { memcpy(d, s, n); }
HID void __aeabi_memcpy(void *d, const void *s, size_t n) { memcpy(d, s, n); }
HID void __aeabi_memmove8(void *d, const void *s, size_t n) { memmove(d, s, n); }
HID void __aeabi_memmove4(void *d, const void *s, size_t n) { memmove(d, s, n); }
HID void __aeabi_memmove(void *d, const void *s, size_t n) { memmove(d, s, n); }
HID void __aeabi_memset8(void *p, size_t n, int c) { memset(p, c, n); }
HID void __aeabi_memset4(void *p, size_t n, int c) { memset(p, c, n); }
HID void __aeabi_memset(void *p, size_t n, int c) { memset(p, c, n); }
HID void __aeabi_memclr8(void *p, size_t n) { memset(p, 0, n); }
HID void __aeabi_memclr4(void *p, size_t n) { memset(p, 0, n); }
HID void __aeabi_memclr(void *p, size_t n) { memset(p, 0, n); }
#endif
