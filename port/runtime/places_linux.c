/* Reserve the fixed ranges before the game starts. If a library occupies
   one, run the program again with a different address layout. Pass the
   retry count and the first occupant's name through the environment. */
#ifndef _WIN32
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/personality.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <unistd.h>

#include "runtime.h"
#include "host_memory.h"

/* what sits in a range, in words: the first mapping's file without its
   folder, or its kind (Windows's: places_windows.c) */
void PORT_HOST_CALL port_host_place_holder(const void *start, size_t length, char *words, size_t size)
{
	const unsigned long first = (unsigned long)start, end = first + (unsigned long)length;
	char line[512];
	FILE *map = fopen("/proc/self/maps", "r");
#ifdef PORT_APP
	snprintf(words, size, "%s", map ? "mapping no longer present" : "owner unavailable");
#else
	snprintf(words, size, "nothing sits there now");
#endif
	while (map && fgets(line, sizeof(line), map))
	{
		unsigned long from = 0, to = 0;
		char *name = strrchr(line, '/');
		if (sscanf(line, "%lx-%lx", &from, &to) != 2 || from >= end || to <= first)
			continue;
		line[strcspn(line, "\n")] = 0;
#ifdef PORT_APP
		if (strchr(line, '['))
			snprintf(words, size, "%.80s sits there", strchr(line, '['));
		else
#endif
		if (name)
			snprintf(words, size, "%.80s sits there", name + 1);
		else
			snprintf(words, size, "other memory of the program sits there");
		break;
	}
	if (map)
		fclose(map);
}

extern char **environ;

/* the most starts the program makes by itself; one is the rule */
#define PORT_AGAIN_MOST 20
/* the stack's usual room. Linux lays a program's libraries out below the
   room its stack may take, so a limit of about 200 MB puts them into the
   second view's place at every start */
#define PORT_STACK_USUAL ((rlim_t)8 << 20)

/* Starts the program again, with its arguments: the libraries then lie
   elsewhere. First with the host's address randomisation off, where they
   sit above 0xf4000000; should that not be allowed (a container may forbid
   it) or not help, with it on, as often as it takes. Returns when the
   program cannot be started again. Before main, and before anything is
   written to the console. */
static void port_start_again(char **argv, int attempts, char *holder)
{
	int count;
	const struct port_host_place *places = port_host_places(&count);
	int persona = personality(0xffffffff);
	struct rlimit stack;
	char left[PORT_PLACE_HOLDER + 16];
	int i, lower;
	if (persona != -1 && attempts >= PORT_AGAIN_MOST)
		/* no start helped. The graphics folder starts the program again
		   too when its views have no place, unless the randomisation is
		   off (graphics_memory.c): off, so that the two do not start it
		   for ever */
		personality((unsigned long)persona | ADDR_NO_RANDOMIZE);
	if (!argv || !argv[0] || attempts >= PORT_AGAIN_MOST)
		return;
	lower = getrlimit(RLIMIT_STACK, &stack) == 0 && stack.rlim_cur != RLIM_INFINITY && stack.rlim_cur > PORT_STACK_USUAL;
	if (lower)
	{
		stack.rlim_cur = PORT_STACK_USUAL;
		lower = setrlimit(RLIMIT_STACK, &stack) == 0;
	}
	if (persona != -1 && !attempts && !(persona & ADDR_NO_RANDOMIZE))
		personality((unsigned long)persona | ADDR_NO_RANDOMIZE);
	else if (persona != -1 && (persona & ADDR_NO_RANDOMIZE) && !lower)
		personality((unsigned long)persona & ~(unsigned long)ADDR_NO_RANDOMIZE); /* it did not help */
	for (i = 0; !holder[0] && i < count; i++)
		if (!places[i].held)
			port_host_place_holder(places[i].start, places[i].length, holder, PORT_PLACE_HOLDER);
	snprintf(left, sizeof(left), "%d %s", attempts + 1, holder);
	if (setenv(PORT_AGAIN_SETTING, left, 1) != 0)
		return;
	fflush(NULL);
	execve("/proc/self/exe", argv, environ);
	if (persona != -1)
		personality((unsigned long)persona); /* the run goes on as it is */
}

/* A restart via /proc/self/exe gives the process the name "exe". Restore
   the program name before any thread can inherit it. */
static void port_name_again(void)
{
	char place[1024];
	ssize_t length = readlink("/proc/self/exe", place, sizeof(place) - 1);
	const char *name;
	if (length <= 0)
		return;
	place[length] = 0;
	name = strrchr(place, '/');
	prctl(PR_SET_NAME, (unsigned long)(uintptr_t)(name ? name + 1 : place), 0, 0, 0); /* 15 letters of it, as at a first start */
}

void port_linux_places(char **argv, char *holder)
{
	if (port_places_before())
		port_name_again();
	if (port_places_hold(0))
		port_start_again(argv, port_host_places_again(NULL), holder);
}
#endif
