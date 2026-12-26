/* movie_test.py preloads this file to log each dlopen request for avcodec
   or avutil. Set PORT_TEST_FILM_NO_LIBRARY to make those requests fail
   and simulate a machine without the decoder. */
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
