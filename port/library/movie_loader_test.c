/* Stands in front of the system's dlopen in the film tests (movie_test.py loads
   it before movie_film_test). It writes down each file of the films' decoder
   that the player asks for. With PORT_TEST_FILM_NO_LIBRARY set none of them is
   there, as on a PC without the decoder. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void *dlopen(const char *name, int flags)
{
	static void *(*real)(const char *, int);
	if (!real)
		*(void **)&real = dlsym(RTLD_NEXT, "dlopen");
	if (name && (strstr(name, "avcodec") || strstr(name, "avutil"))) {
		fprintf(stderr, "asked %s\n", name);
		if (getenv("PORT_TEST_FILM_NO_LIBRARY"))
			return NULL;
	}
	return real(name, flags);
}
