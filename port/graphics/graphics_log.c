/* port/graphics/graphics_log.c: prints device messages to standard error
   at most once per message address. */

#define _GNU_SOURCE
#include <pthread.h>
#include <stdio.h>

#include "graphics_core.h"

/* the kinds of messages kept (the device has about 60) */
#define PORT_NOTES_MOST 128

void port_graphics_note(char const *message)
{
	/* All threads share the table. Callers supply stable message addresses.
	   Warn on the first new address past capacity, then suppress all messages. */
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
