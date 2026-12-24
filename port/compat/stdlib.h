/* port/compat/stdlib.h: the general C library calls the game makes, each
   __cdecl (see port_crt.h; abs is declared there, as math.h gives it too).
   The host's C library provides them, except rand on an ELF host, which
   the port's runtime gives Microsoft's sequence, and qsort on every host,
   which is the port's own sort. */

#ifndef PORT_STDLIB_H
#define PORT_STDLIB_H

#include "port_crt.h"

PORT_EXTERN_C_BEGIN

int __cdecl atoi(const char *text);
/* Microsoft's rand (0 to 32767, its own sequence; see the port's runtime):
   the host's has another generator and range */
int __cdecl rand(void) PORT_MICROSOFT(rand);
void *__cdecl calloc(size_t count, size_t size);
void __cdecl free(void *address);
/* the compare function is __cdecl, whatever the file's default, and the
   game declares its compare functions so. The port's own sort on every
   host (port_qsort in the port's runtime): each host's library has its own
   order for elements that compare equal, which a player would see in the
   lobby's lists. Up to eight are left as the console leaves them, more
   keep the order they had */
void __cdecl qsort(void *base, size_t count, size_t size,
	int (__cdecl *compare)(const void *, const void *)) PORT_RUNTIME(qsort);

PORT_EXTERN_C_END

#endif /* PORT_STDLIB_H */
