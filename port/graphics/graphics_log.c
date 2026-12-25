/* port/graphics/graphics_log.c: the device's lines in the log, each said once. */

#define _GNU_SOURCE
#include <pthread.h>
#include <stdio.h>

#include "graphics_core.h"

/* the kinds of messages kept (the device has about 60) */
#define PORT_NOTES_MOST 128

void port_graphics_note(char const *message)
{
	/* each distinct message once (by its address: the callers pass literals). Under a lock, as the
	   drawing threads and the window's have words of their own to say; with the table full one line
	   says so and the rest stay quiet */
	static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
	static char const *seen[PORT_NOTES_MOST];
	static int count, full;
	int i;
	pthread_mutex_lock(&lock);
	for (i = 0; i < count && seen[i] != message; i++)
	{
	}
	if (i == count && !full)
	{
		if (count < PORT_NOTES_MOST)
			seen[count++] = message;
		else
		{
			full = 1;
			message = "graphics: more kinds of notes than the device keeps: the others are not printed";
		}
		fprintf(stderr, "%s\n", message);
	}
	pthread_mutex_unlock(&lock);
}
