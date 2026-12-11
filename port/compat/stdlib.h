/* port/compat/stdlib.h: the general C library calls the game makes, each
   __cdecl (see port_crt.h; abs is declared there, as math.h gives it too).
   The host's C library provides them. */

#ifndef PORT_STDLIB_H
#define PORT_STDLIB_H

#include "port_crt.h"

PORT_EXTERN_C_BEGIN

int __cdecl atoi(const char *text);
int __cdecl rand(void);
void *__cdecl calloc(size_t count, size_t size);
void __cdecl free(void *address);
/* the compare function is __cdecl, whatever the file's default, and the
   game declares its compare functions so */
void __cdecl qsort(void *base, size_t count, size_t size,
	int (__cdecl *compare)(const void *, const void *));

PORT_EXTERN_C_END

#endif /* PORT_STDLIB_H */
