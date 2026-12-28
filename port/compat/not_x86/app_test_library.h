/* How the tests that load the game library as an app does find its calls and read their settings.
   Part of app_test.c and of app_film_test.c. */
#ifndef PORT_APP_TEST_LIBRARY_H
#define PORT_APP_TEST_LIBRARY_H

#include "app.h"
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(test) do { if (!(test)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #test); exit(1); } } while (0)

/* the library, and its calls as the host finds them */
static struct
{
	void *handle;
	__typeof__(&port_start) start;
	__typeof__(&port_status) status;
	__typeof__(&port_pause) pause;
	__typeof__(&port_resume) resume;
	__typeof__(&port_stop) stop;
	__typeof__(&port_last) last;
} game;

#define FIND(name) CHECK((game.name = dlsym(game.handle, "port_" #name)))

/* Loads the library at PATH into game. The test ends if a call is missing or a game runs already. */
static void open_library(const char *path)
{
	game.handle = dlopen(path, RTLD_NOW | RTLD_LOCAL);
	if (!game.handle)
		fprintf(stderr, "%s\n", dlerror());
	CHECK(game.handle);
	FIND(start);
	FIND(status);
	FIND(pause);
	FIND(resume);
	FIND(stop);
	FIND(last);
	CHECK(game.status().state == PORT_IDLE);
}

/* Splits a NAME=value argument in place and returns it as a setting. */
static struct port_setting_pair split_setting(char *word)
{
	char *value = strchr(word, '=');
	CHECK(value);
	*value++ = 0;
	return (struct port_setting_pair){word, value};
}

#endif
