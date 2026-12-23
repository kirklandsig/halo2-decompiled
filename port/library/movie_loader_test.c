/* A test's stand-in for the system's call that loads a library: it notes
   each file of the films' decoder that the film player asks for, and where
   PORT_TEST_FILM_NO_LIBRARY is set it answers that the file is not there,
   as on a machine without the decoder. port/library/movie_test.py loads
   it in front of movie_film_test; it is in no game. */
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
