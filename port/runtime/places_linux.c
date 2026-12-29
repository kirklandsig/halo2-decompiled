/* Reserve the fixed ranges before the game starts. If a library occupies
   one, run the program again with a different address layout. Pass the
   retry count and the first occupant's name through the environment. */
#ifndef _WIN32
#define _GNU_SOURCE
#include <limits.h>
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
	char line[PATH_MAX + 128]; /* a mapping's addresses and marks, and its file's whole path */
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

/* One restart usually suffices. Linux counts restarts across execve calls.
   The same limit in places_windows.c counts children the original process creates. */
#define PORT_AGAIN_MOST 20
#define PORT_PERSONALITY_QUERY 0xfffffffful
/* The usual stack limit. Linux puts libraries below the space reserved
   for the stack. A limit of about 200 MB puts them in the range for the
   second mapping of graphics memory at every start. host_memory.h lists
   the ranges. */
#define PORT_STACK_USUAL ((rlim_t)8 << 20)

/* Restarts the program with the same arguments to move the libraries
   out of the game's fixed ranges. It tries at most PORT_AGAIN_MOST times.
   It lowers a large finite stack limit to PORT_STACK_USUAL.
   On the first retry it tries to turn address randomization off if it
   is on, so the libraries lie above 0xf4000000. If it is already off,
   the program tries to turn it on unless it just lowered the stack limit.
   A container may forbid either change.
   attempts is the number of new starts made so far. holder says what sat in
   the way of the first start. If it is empty, this function fills it from the
   first place that is lacking. PORT_AGAIN_SETTING hands both to the next start.
   This function returns only if it cannot restart the program. It then
   restores the previous stack limit and address layout settings. */
static void port_start_again(char **argv, int attempts, char *holder)
{
	int count;
	const struct port_host_place *places = port_host_places(&count);
	int persona = personality(PORT_PERSONALITY_QUERY);
	struct rlimit stack, usual;
	char left[PORT_PLACE_HOLDER + 16];
	int i, lower;
	if (!argv || !argv[0] || attempts >= PORT_AGAIN_MOST)
		return;
	lower = getrlimit(RLIMIT_STACK, &stack) == 0 && stack.rlim_cur != RLIM_INFINITY && stack.rlim_cur > PORT_STACK_USUAL;
	if (lower)
	{
		usual = stack;
		usual.rlim_cur = PORT_STACK_USUAL;
		lower = setrlimit(RLIMIT_STACK, &usual) == 0;
	}
	if (persona != -1 && !attempts && !(persona & ADDR_NO_RANDOMIZE))
		personality((unsigned long)persona | ADDR_NO_RANDOMIZE);
	else if (persona != -1 && (persona & ADDR_NO_RANDOMIZE) && !lower)
		personality((unsigned long)persona & ~(unsigned long)ADDR_NO_RANDOMIZE); /* it did not help */
	for (i = 0; !holder[0] && i < count; i++)
		if (!places[i].held)
			port_host_place_holder(places[i].start, places[i].length, holder, PORT_PLACE_HOLDER);
	snprintf(left, sizeof(left), "%d %s", attempts + 1, holder);
	if (setenv(PORT_AGAIN_SETTING, left, 1) == 0)
	{
		fflush(NULL);
		execve("/proc/self/exe", argv, environ);
		unsetenv(PORT_AGAIN_SETTING);
	}
	/* no new start: the run goes on as it was */
	if (lower)
		setrlimit(RLIMIT_STACK, &stack);
	if (persona != -1)
		personality((unsigned long)persona);
}

/* Restore the program's name before any thread can inherit the process
   name. A restart through /proc/self/exe gives the process the name "exe". */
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

/* Holds the fixed places at the program's start. If something sits in one,
   it starts the program again and does not come back. If no new start is to
   be had, it returns without the place, and memory.c reports that when the
   place is needed.
   argv is the program's own list of arguments. holder must be memory.c's
   port_again_holder, with room for PORT_PLACE_HOLDER characters. After a new
   start port_places_before has filled it already. */
void port_linux_places(char **argv, char *holder)
{
	if (port_places_before())
		port_name_again();
	if (port_places_hold(0))
		port_start_again(argv, port_host_places_again(NULL), holder);
}
#endif
