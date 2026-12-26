/* Declare the game's general C library calls. The port supplies the
   console's random sequence on ELF hosts and one sort on every host.
   port_crt.h declares abs for both this header and math.h. */

#ifndef PORT_STDLIB_H
#define PORT_STDLIB_H

#include "port_crt.h"

PORT_EXTERN_C_BEGIN

int __cdecl atoi(const char *text);
/* The game expects values from 0 through 32767. */
int __cdecl rand(void) PORT_MICROSOFT(rand);
void *__cdecl calloc(size_t count, size_t size);
void __cdecl free(void *address);
/* Sorts the array with the port's own qsort on every host so players see the same order of ties
   in the lobby lists. The game declares its comparators __cdecl even in fastcall files. */
void __cdecl qsort(void *base, size_t count, size_t size,
	int (__cdecl *compare)(const void *, const void *)) PORT_RUNTIME(qsort);

PORT_EXTERN_C_END

#endif /* PORT_STDLIB_H */
