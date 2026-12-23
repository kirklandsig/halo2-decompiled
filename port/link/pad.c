/* port/link/pad.c: a scripted gamepad for port/link.py's runs (--press).
   With HALO2_PORT_LINK_PAD set, a thread plugs one gamepad into the
   runtime's first free port at the start and then presses the buttons the
   script names at the times it gives, through the runtime's own backend
   calls (port/runtime/host_input.h), as a host input device would. A run
   with no input device can so go past a screen that waits for a button
   (the title screen's start button). Without the variable it does nothing.

   The script: entries separated by commas, each BUTTON@SECONDS or
   BUTTON@SECONDS/HOLD: the button goes down SECONDS after the program
   starts and up HOLD seconds later (default 0.5). BUTTON is one of the
   game's own button names (its text parser's list, the order the runtime's
   input follows): a-button, b-button, x-button, y-button, black-button,
   white-button, left-trigger, right-trigger (analog buttons, pressed at
   255), dpad-up, dpad-down, dpad-left, dpad-right, start-button,
   back-button, left-thumb, right-thumb (digital buttons). Entries are
   followed in the order of their times (of two with the same time, the
   first in the script first); one that overlaps the one before waits for
   it to end. An entry that is not of that form, or whose time or hold is
   past PAD_MOST_SECONDS, is reported and left out. Each press and release
   is written to the standard error as "port link: pad: ..." with its time,
   which link.py lists. */

#define _GNU_SOURCE
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "../runtime/host_input.h"

#define PAD_ENTRIES 64
/* a day: no run is longer, and a larger number (or an infinity) is more than
   the host's sleep takes */
#define PAD_MOST_SECONDS 86400.0

struct pad_button
{
	const char *name;
	int analog;          /* the analog button's index, or -1 */
	unsigned short bits; /* the digital button's bit */
};

/* the game's names, in its own order (analog first, then digital) */
static const struct pad_button pad_buttons[] = {
	{"a-button", 0, 0}, {"b-button", 1, 0}, {"x-button", 2, 0}, {"y-button", 3, 0},
	{"black-button", 4, 0}, {"white-button", 5, 0}, {"left-trigger", 6, 0}, {"right-trigger", 7, 0},
	{"dpad-up", -1, 0x01}, {"dpad-down", -1, 0x02}, {"dpad-left", -1, 0x04}, {"dpad-right", -1, 0x08},
	{"start-button", -1, 0x10}, {"back-button", -1, 0x20}, {"left-thumb", -1, 0x40},
	{"right-thumb", -1, 0x80},
};

struct pad_entry
{
	const struct pad_button *button;
	double at;
	double hold;
	int order; /* its place in the script */
};

static struct pad_entry pad_entries[PAD_ENTRIES];
static int pad_count;
static struct timespec pad_start;

static double pad_now(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (double)(t.tv_sec - pad_start.tv_sec) + (double)(t.tv_nsec - pad_start.tv_nsec) / 1e9;
}

static void pad_sleep_until(double at)
{
	double left = at - pad_now();
	if (left > 0)
	{
		struct timespec t;
		t.tv_sec = (time_t)left;
		t.tv_nsec = (long)((left - (double)t.tv_sec) * 1e9);
		while (nanosleep(&t, &t) != 0 && errno == EINTR)
			;
	}
}

static int pad_compare(const void *a, const void *b)
{
	const struct pad_entry *x = a, *y = b;
	if (x->at != y->at)
		return x->at < y->at ? -1 : 1;
	return x->order - y->order;
}

static void pad_set(int port, const struct pad_button *button, int down)
{
	unsigned char analog[8];
	unsigned short bits = 0;
	memset(analog, 0, sizeof(analog));
	if (down)
	{
		if (button->analog >= 0)
			analog[button->analog] = 255;
		else
			bits = button->bits;
	}
	port_gamepad_set_state(port, bits, analog, 0, 0, 0, 0);
}

static void *pad_thread(void *unused)
{
	int i, port;
	(void)unused;
	port = port_gamepad_claim();
	fprintf(stderr, "port link: pad: plugged into port %d at %.2f s\n", port, pad_now());
	if (port < 0)
		return 0;
	for (i = 0; i < pad_count; i++)
	{
		pad_sleep_until(pad_entries[i].at);
		pad_set(port, pad_entries[i].button, 1);
		fprintf(stderr, "port link: pad: %s down at %.2f s\n", pad_entries[i].button->name, pad_now());
		pad_sleep_until(pad_now() + pad_entries[i].hold);
		pad_set(port, pad_entries[i].button, 0);
		fprintf(stderr, "port link: pad: %s up at %.2f s\n", pad_entries[i].button->name, pad_now());
	}
	return 0;
}

/* a number of seconds, from text to end (its last character's next): 0 when
   it is not one, is negative or is past PAD_MOST_SECONDS */
static int pad_seconds(const char *text, const char *end, double *seconds)
{
	char *stop;
	*seconds = strtod(text, &stop);
	/* a not-a-number fails the first comparison too */
	return stop == end && stop != text && *seconds >= 0 && *seconds <= PAD_MOST_SECONDS;
}

/* one entry, its spaces taken off: 0 when it is not of the form above */
static int pad_entry_read(const char *entry, const char *end, struct pad_entry *e)
{
	const char *at = memchr(entry, '@', end - entry), *hold;
	size_t n;
	if (!at)
		return 0;
	e->button = 0;
	for (n = 0; n < sizeof(pad_buttons) / sizeof(pad_buttons[0]); n++)
		if (strlen(pad_buttons[n].name) == (size_t)(at - entry) && !memcmp(entry, pad_buttons[n].name, at - entry))
			e->button = &pad_buttons[n];
	at++;
	hold = memchr(at, '/', end - at);
	e->hold = 0.5;
	if (hold && (!pad_seconds(hold + 1, end, &e->hold) || e->hold == 0))
		return 0;
	return e->button && pad_seconds(at, hold ? hold : end, &e->at);
}

/* reads the script; a bad entry is reported and left out */
static void pad_parse(const char *script)
{
	while (*script)
	{
		const char *entry, *end;
		while (*script == ' ')
			script++;
		entry = script;
		while (*script && *script != ',')
			script++;
		end = script;
		if (*script)
			script++;
		while (end > entry && end[-1] == ' ')
			end--;
		if (end == entry)
			continue;
		if (pad_count == PAD_ENTRIES || !pad_entry_read(entry, end, &pad_entries[pad_count]))
		{
			fprintf(stderr, "port link: pad: entry left out: %.*s\n", (int)(end - entry), entry);
			continue;
		}
		pad_entries[pad_count].order = pad_count;
		pad_count++;
	}
	qsort(pad_entries, pad_count, sizeof(pad_entries[0]), pad_compare);
}

/* runs before main, with the other files' static constructors */
__attribute__((constructor)) static void pad_start_script(void)
{
	pthread_t thread;
	const char *script = getenv("HALO2_PORT_LINK_PAD");
	if (!script || !*script)
		return;
	clock_gettime(CLOCK_MONOTONIC, &pad_start);
	pad_parse(script);
	if (pthread_create(&thread, 0, pad_thread, 0) == 0)
		pthread_detach(thread);
}
