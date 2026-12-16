/* port/runtime/gamepad_script.c: a scripted gamepad for runs with no input
   device (a headless run, a test). With HALO2_PORT_GAMEPAD_SCRIPT naming a
   plain-text file, the game's XInitDevices starts the script in place of
   the event-device search (gamepad_evdev.c): a gamepad is plugged into the
   first port at once, and its buttons and sticks change at the times the
   file gives, through the same slot calls a host backend uses (input.c).

   The file: one step per line; a '#' starts a comment; blank lines are
   skipped. Each step is a time and an action:

       TIME press BUTTON [HOLD]     down at TIME, up HOLD later (default
                                    0.5 s)
       TIME down BUTTON [AMOUNT]    held from TIME; AMOUNT 0 to 1 for an
                                    analog button (default 1, fully down)
       TIME up BUTTON
       TIME tap BUTTON              down at TIME for exactly one of the
                                    game's reads of the gamepad (its next
                                    XInputGetState of the port), then up
       TIME stick left|right X Y    a stick's position, X and Y from -1 to 1,
                                    right and up positive; it stays there
                                    until the next stick step
       TIME release                 every button up, both sticks centred
       TIME unplug                  the gamepad taken out of the port
       TIME plug                    and put back (with its last state)

   TIME and HOLD count seconds, or the game's reads of the gamepad with an
   'r' after a whole number:

       SECONDS      after the script starts (the game's XInitDevices, early
                    in its start-up)
       +SECONDS     after the time of the line before
       READSr       after the game has read the gamepad READS times since
                    the script started: the step is made just before the
                    next read, so that read is the first to see it
       +READSr      READS reads after the line before was made (or after
                    its time, when that is in reads too)

   A hold in reads ("press a-button 3r") keeps the button down for exactly
   that many reads. The game reads the gamepad once a frame or so, so read
   counts follow the game however slow its frames are; a time in reads is
   made by the game's own read (the runtime's call before each read,
   port_gamepad_port_calls), never early or late by one. The game does not
   read an empty port, so plug takes a time in seconds.

   Steps run in the order of their times (a press's release is a step of
   its own, so presses may overlap); steps at one time reach the game
   together, as one state; the file's order breaks ties. Seconds and reads
   are two clocks: each runs its own steps in its own order, and a line
   timed after a line of the other clock (+2 after 120r) counts from the
   moment that line was made. Taps come one at a time: the steps at a time
   that has a tap wait, while an earlier tap's button is still down or its
   release has not been read yet, so two taps never merge into one press
   (a tap one read after another comes two reads after it: the release
   needs a read of its own). Other steps do not wait; a later step's time
   stays the file's. BUTTON is one of the game's own button names,
   the text parser's list (user_interface_text_parser.cpp), in the order
   the game numbers them: a-button, b-button, x-button, y-button,
   black-button, white-button, left-trigger, right-trigger (analog),
   dpad-up, dpad-down, dpad-left, dpad-right, start-button, back-button,
   left-thumb, right-thumb (digital). The state is in the game's terms
   (host_input.h): analog buttons 0 to 255 by index, digital buttons by
   bit (dpad up 0x01 ... right thumb 0x80), sticks -32767 to 32767 with y
   up.

   With HALO2_PORT_GAMEPAD_SCRIPT_FOLLOW=1 the script follows its file:
   lines added to it while the program runs become steps (every 50 ms the
   file is read again from the end of its last whole line; a line without
   its end of line waits for it). A new line's +TIME counts from the moment
   it was read (the first of the lines read together; the others count from
   the line before, as in the file), and a time that has passed is made at
   once. So a program outside the game can append "+0 tap a-button" when it
   sees the screen it waits for. The followed script never ends.

   A line the script cannot read is reported on the standard error with
   its number and left out; the rest still runs. Each step is written to
   the standard error as it is made ("port runtime: gamepad script: ..."),
   with its time and line, and the read count for a step timed in reads,
   so a run's log shows what the game was given and when (a tap's release
   as "BUTTON up (read by the game)"). After the last step, and the last
   tap's release, the gamepad stays plugged in with its last state.

   The script owns the first port from the start of the program: while
   HALO2_PORT_GAMEPAD_SCRIPT names a file that can be opened,
   port_gamepad_claim never hands that port to another source (the
   window's keyboard and mouse, which claims a port at the game's first
   frame, before XInitDevices), which gets the next free one;
   port_gamepad_script_port (host_input.h) gives that port, or -1. A file
   that cannot be read is reported, and no gamepad is plugged in (the
   event devices are not searched either); its port is free for a claim. */

#ifdef _WIN32
#include "host_windows.h" /* the same calls on Windows */
#else
#define _GNU_SOURCE
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#endif

#include "runtime.h"

#define PORT_SCRIPT_PORT 0          /* the first gamepad slot */
#define PORT_SCRIPT_LINE 512        /* the longest line read whole */
#define PORT_SCRIPT_DEFAULT_HOLD 0.5
#define PORT_SCRIPT_POLL 0.002      /* how often the thread looks again while
                                       something waits on the game */
#define PORT_SCRIPT_READS_POLL 0.01 /* and while a step waits on the reads */
#define PORT_SCRIPT_FOLLOW_POLL 0.05 /* how often a followed file is read */

enum port_script_action
{
	PORT_SCRIPT_DOWN,
	PORT_SCRIPT_UP,
	PORT_SCRIPT_STICK,
	PORT_SCRIPT_RELEASE,
	PORT_SCRIPT_UNPLUG,
	PORT_SCRIPT_PLUG,
	PORT_SCRIPT_TAP
};

/* the two clocks a time counts on */
enum port_script_clock
{
	PORT_SCRIPT_SECONDS,
	PORT_SCRIPT_READS
};

/* the game's button names in its own order: analog buttons 0-7, then the
   digital buttons' bits */
static const struct
{
	const char *name;
	int analog;          /* the analog button's index, or -1 */
	unsigned short bit;  /* the digital button's bit */
} port_script_buttons[] = {
	{"a-button", 0, 0}, {"b-button", 1, 0}, {"x-button", 2, 0}, {"y-button", 3, 0},
	{"black-button", 4, 0}, {"white-button", 5, 0}, {"left-trigger", 6, 0}, {"right-trigger", 7, 0},
	{"dpad-up", -1, 0x01}, {"dpad-down", -1, 0x02}, {"dpad-left", -1, 0x04}, {"dpad-right", -1, 0x08},
	{"start-button", -1, 0x10}, {"back-button", -1, 0x20}, {"left-thumb", -1, 0x40},
	{"right-thumb", -1, 0x80},
};
#define PORT_SCRIPT_BUTTONS ((int)(sizeof(port_script_buttons) / sizeof(port_script_buttons[0])))

/* a time as the file gives it */
struct port_script_time
{
	int relative;    /* +TIME */
	int clock;       /* enum port_script_clock */
	double value;
};

struct port_script_step
{
	int order;       /* the step's place in the file, for equal times */
	int line;
	enum port_script_action action;
	int button;      /* index into port_script_buttons */
	int stick;       /* 0 left, 1 right */
	double x, y;     /* a stick's position, or a button's amount in x */
	int clock;       /* the clock its time counts on */
	int resolved;    /* its time is known: at */
	double at;       /* seconds after the script's start, or reads */
	int anchor;      /* not resolved yet: the step whose making sets the
	                    time (its index), offset later in this clock */
	double offset;
	int made;
	double made_seconds; /* when it was made, on each clock */
	double made_reads;
};

struct port_script
{
	struct port_script_step *steps;
	int count;
	int capacity;
	/* the line before (its first step), which a +TIME counts from; -1:
	   the moment the lines were read, at base_seconds and base_reads */
	int previous;
	double base_seconds;
	double base_reads;
};

/* ---- reading the file ---- */

static void port_script_report(const char *path, int line, const char *what, const char *text)
{
	fprintf(stderr, "port runtime: gamepad script: %s, line %d: %s%s%s; left out\n", path, line, what,
		text ? ": " : "", text ? text : "");
}

static int port_script_add(struct port_script *script, const struct port_script_step *step)
{
	if (script->count == script->capacity)
	{
		int capacity = script->capacity ? script->capacity * 2 : 64;
		struct port_script_step *steps =
			(struct port_script_step *)realloc(script->steps, (size_t)capacity * sizeof(*steps));
		if (!steps)
			return -1;
		script->steps = steps;
		script->capacity = capacity;
	}
	script->steps[script->count] = *step;
	script->steps[script->count].order = script->count;
	script->count++;
	return 0;
}

/* a number, the whole word; 0 when the word is not one */
static int port_script_number(const char *word, double *value)
{
	char *end;
	if (!word || !*word)
		return 0;
	errno = 0;
	*value = strtod(word, &end);
	return *end == 0 && errno == 0 && *value == *value;
}

/* a time or a hold: seconds, or a whole number of reads with an 'r'
   after it; 0 when the word is neither */
static int port_script_amount(const char *word, struct port_script_time *time)
{
	char digits[32];
	size_t length = word ? strlen(word) : 0;
	time->clock = PORT_SCRIPT_SECONDS;
	if (length >= 2 && length < sizeof(digits) && word[length - 1] == 'r')
	{
		size_t i;
		for (i = 0; i + 1 < length; i++)
			if (word[i] < '0' || word[i] > '9')
				return 0;
		memcpy(digits, word, length - 1);
		digits[length - 1] = 0;
		time->clock = PORT_SCRIPT_READS;
		return port_script_number(digits, &time->value);
	}
	return port_script_number(word, &time->value);
}

static int port_script_button(const char *word)
{
	int i;
	for (i = 0; word && i < PORT_SCRIPT_BUTTONS; i++)
		if (strcmp(word, port_script_buttons[i].name) == 0)
			return i;
	return -1;
}

/* reads one line's words into a step (two for a press: its release's time
   is the hold, after the press); the number of steps it gave, or 0 with
   *problem set; -1 for a line with nothing on it */
static int port_script_parse_line(char *text, struct port_script_step *steps, struct port_script_time *when,
	struct port_script_time *hold, const char **problem, const char **word_at)
{
	char *words[8];
	int count = 0, extra;
	char *save = NULL, *word;
	struct port_script_step *step = &steps[0];
	char *comment = strchr(text, '#');
	if (comment)
		*comment = 0;
	for (word = strtok_r(text, " \t\r\n", &save); word && count < 8; word = strtok_r(NULL, " \t\r\n", &save))
		words[count++] = word;
	*problem = NULL;
	*word_at = NULL;
	if (count == 0)
		return -1; /* nothing on the line */
	if (word)
	{
		*problem = "too many words";
		return 0;
	}
	when->relative = words[0][0] == '+';
	if (!port_script_amount(words[0] + when->relative, when) || when->value < 0)
	{
		*problem = "not a time (seconds, or reads with an r after a whole number)";
		*word_at = words[0];
		return 0;
	}
	if (count < 2)
	{
		*problem = "no action";
		return 0;
	}
	memset(step, 0, sizeof(*step));
	extra = count - 2;
	if (strcmp(words[1], "press") == 0 || strcmp(words[1], "down") == 0)
	{
		int press = words[1][0] == 'p';
		double value = 1.0;
		if (extra < 1 || extra > 2)
		{
			*problem = press ? "press takes a button and a hold time" : "down takes a button and an amount";
			return 0;
		}
		step->button = port_script_button(words[2]);
		if (step->button < 0)
		{
			*problem = "not one of the game's button names";
			*word_at = words[2];
			return 0;
		}
		hold->relative = 1;
		hold->clock = PORT_SCRIPT_SECONDS;
		hold->value = PORT_SCRIPT_DEFAULT_HOLD;
		if (extra == 2 && (press ? !port_script_amount(words[3], hold) || hold->value <= 0 :
			!port_script_number(words[3], &value) || value < 0 || value > 1))
		{
			*problem = press ? "the hold time is not a number above 0 (seconds, or reads with an r)" :
				"the amount is not a number from 0 to 1";
			*word_at = words[3];
			return 0;
		}
		step->action = PORT_SCRIPT_DOWN;
		step->x = press ? 1.0 : value;
		if (!press)
			return 1;
		steps[1] = *step;
		steps[1].action = PORT_SCRIPT_UP;
		return 2;
	}
	if (strcmp(words[1], "tap") == 0 || strcmp(words[1], "up") == 0)
	{
		int tap = words[1][0] == 't';
		if (extra != 1)
		{
			*problem = tap ? "tap takes a button" : "up takes a button";
			return 0;
		}
		step->button = port_script_button(words[2]);
		if (step->button < 0)
		{
			*problem = "not one of the game's button names";
			*word_at = words[2];
			return 0;
		}
		step->action = tap ? PORT_SCRIPT_TAP : PORT_SCRIPT_UP;
		step->x = tap ? 1.0 : 0.0;
		return 1;
	}
	if (strcmp(words[1], "stick") == 0)
	{
		if (extra != 3 || (strcmp(words[2], "left") != 0 && strcmp(words[2], "right") != 0))
		{
			*problem = "stick takes left or right and two numbers";
			return 0;
		}
		if (!port_script_number(words[3], &step->x) || !port_script_number(words[4], &step->y) ||
			step->x < -1 || step->x > 1 || step->y < -1 || step->y > 1)
		{
			*problem = "a stick's position is two numbers from -1 to 1";
			return 0;
		}
		step->action = PORT_SCRIPT_STICK;
		step->stick = words[2][0] == 'r';
		return 1;
	}
	if (strcmp(words[1], "release") == 0 || strcmp(words[1], "unplug") == 0 || strcmp(words[1], "plug") == 0)
	{
		if (extra != 0)
		{
			*problem = "this action takes nothing more";
			return 0;
		}
		step->action = words[1][0] == 'r' ? PORT_SCRIPT_RELEASE :
			words[1][0] == 'u' ? PORT_SCRIPT_UNPLUG : PORT_SCRIPT_PLUG;
		if (step->action == PORT_SCRIPT_PLUG && when->clock == PORT_SCRIPT_READS)
		{
			*problem = "plug takes a time in seconds (the game does not read an empty port)";
			*word_at = words[0];
			return 0;
		}
		return 1;
	}
	*problem = "not an action (press, down, up, tap, stick, release, unplug, plug)";
	*word_at = words[1];
	return 0;
}

/* a step's time from the file's: an absolute time is known at once; a
   relative one counts from the step it follows (anchor, or the moment the
   lines were read when -1): from its time when that is known and on the
   same clock, from the moment it was made when it has been, and otherwise
   once it is made (port_script_resolve) */
static void port_script_place(struct port_script *script, struct port_script_step *step,
	const struct port_script_time *time, int anchor)
{
	const struct port_script_step *a = anchor >= 0 ? &script->steps[anchor] : NULL;
	step->clock = time->clock;
	step->resolved = 1;
	step->anchor = -1;
	step->offset = 0;
	if (!time->relative)
		step->at = time->value;
	else if (!a)
		step->at = (time->clock == PORT_SCRIPT_SECONDS ? script->base_seconds : script->base_reads) + time->value;
	else if (a->resolved && a->clock == time->clock)
		step->at = a->at + time->value;
	else if (a->made)
		step->at = (time->clock == PORT_SCRIPT_SECONDS ? a->made_seconds : a->made_reads) + time->value;
	else
	{
		step->resolved = 0;
		step->anchor = anchor;
		step->offset = time->value;
	}
}

/* one line of the file read into steps; 1 when the line gave steps */
static int port_script_take_line(struct port_script *script, const char *path, char *text, int line)
{
	struct port_script_step steps[2];
	struct port_script_time when, hold;
	const char *problem, *word;
	int n, first;
	n = port_script_parse_line(text, steps, &when, &hold, &problem, &word);
	if (n < 0)
		return 0;
	if (n == 0)
	{
		port_script_report(path, line, problem, word);
		return 0;
	}
	steps[0].line = line;
	port_script_place(script, &steps[0], &when, script->previous);
	if (port_script_add(script, &steps[0]) != 0)
	{
		port_script_report(path, line, "no memory for it", NULL);
		return 0;
	}
	first = script->count - 1;
	if (n == 2)
	{
		/* the press's release, its hold after the press */
		steps[1].line = line;
		port_script_place(script, &steps[1], &hold, first);
		if (port_script_add(script, &steps[1]) != 0)
		{
			port_script_report(path, line, "no memory for it", NULL);
			script->count--;
			return 0;
		}
	}
	script->previous = first;
	return 1;
}

/* a file's bytes from offset to its end, with a 0 after them; NULL when
   the file cannot be read (reported when loud) */
static char *port_script_load(const char *path, long offset, long *size, int loud)
{
	FILE *file = path ? fopen(path, "rb") : NULL;
	char *data = NULL;
	long length = 0, capacity = 0;
	if (!file)
	{
		if (loud)
			fprintf(stderr, "port runtime: gamepad script: %s cannot be read (%s); no gamepad plugged in\n",
				path ? path : "(none)", strerror(errno));
		return NULL;
	}
	if (offset > 0 && fseek(file, offset, SEEK_SET) != 0)
		length = -1; /* nothing past the offset */
	for (;;)
	{
		size_t got;
		if (capacity - length < 4096)
		{
			long more = capacity * 2 + 4096;
			char *grown = (char *)realloc(data, (size_t)more);
			if (!grown)
				break;
			data = grown;
			capacity = more;
		}
		if (length < 0)
		{
			length = 0;
			break;
		}
		got = fread(data + length, 1, (size_t)(capacity - length - 1), file);
		if (got == 0)
			break;
		length += (long)got;
	}
	fclose(file);
	if (!data)
		return NULL;
	data[length] = 0;
	*size = length;
	return data;
}

/* a file's text read into steps, a line at a time; the number of lines
   read as steps. *used is the end of the last line taken: when following,
   a last line without its end of line is left for the next read */
static int port_script_take_text(struct port_script *script, const char *path, const char *data, long size,
	long *used, int *line, int following)
{
	char text[PORT_SCRIPT_LINE];
	long start = 0;
	int lines = 0;
	while (start < size)
	{
		const char *end = (const char *)memchr(data + start, '\n', (size_t)(size - start));
		long length = end ? (long)(end - (data + start)) : size - start;
		if (!end && following)
			break; /* its end of line is still to come */
		(*line)++;
		if (length >= (long)sizeof(text) - 1)
			port_script_report(path, *line, "longer than the script reads", NULL);
		else
		{
			memcpy(text, data + start, (size_t)length);
			text[length] = 0;
			lines += port_script_take_line(script, path, text, *line);
		}
		start += length + (end ? 1 : 0);
	}
	*used = start;
	return lines;
}

/* reads a script file into steps; the number of lines read as steps, or
   -1 when the file cannot be read (both reported) */
static int port_script_read(const char *path, struct port_script *script, int following, long *used, int *line)
{
	long size = 0;
	char *data = port_script_load(path, 0, &size, 1);
	int lines;
	memset(script, 0, sizeof(*script));
	script->previous = -1;
	*used = 0;
	*line = 0;
	if (!data)
		return -1;
	lines = port_script_take_text(script, path, data, size, used, line, following);
	free(data);
	return lines;
}

/* ---- running it ---- */

/* the script and its gamepad, shared by the script's thread and the
   game's reads (port_script_before_read), under port_script_lock; the
   lock is taken before input.c's, never after */
static pthread_mutex_t port_script_lock = PTHREAD_MUTEX_INITIALIZER;
static struct port_script port_script_running;
static const char *port_script_path;  /* the start's own copy of the name */
static const char *port_script_asked; /* the name in the environment */
static struct timespec port_script_start_time;
static int port_script_follow;
static long port_script_offset;  /* a followed file: the end of its last whole line */
static int port_script_lines;    /* its lines so far */
static int port_script_first;    /* every step before it is made */
/* the port the script's start gave (port_gamepad_script_port, read with
   no lock): the first, or -1 when the file could not be read; written
   once, by the start */
#define PORT_SCRIPT_NOT_STARTED (-2)
static volatile int port_script_started_port = PORT_SCRIPT_NOT_STARTED;
/* the game's reads of the port since the script started: calls of
   port_script_before_read */
static unsigned long port_script_reads;

struct port_script_state
{
	unsigned short buttons;
	unsigned char analog[8];
	short sticks[4];
	int plugged;
};

static struct port_script_state port_script_pad;
/* the taps: the lines of the buttons still down until the game's read
   (by button, 0 for none; a line, not a step, since a followed file's
   steps move when they grow), and whether the release of the last ones
   waits for a read too (a next tap waits for it) */
static int port_script_tapped[PORT_SCRIPT_BUTTONS];
static int port_script_taps_down, port_script_release_unread;

static double port_script_now(void)
{
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	return (double)(now.tv_sec - port_script_start_time.tv_sec) +
		(double)(now.tv_nsec - port_script_start_time.tv_nsec) / 1e9;
}

static void port_script_sleep_until(double at)
{
	double left = at - port_script_now();
	struct timespec wait;
	if (left <= 0)
		return;
	wait.tv_sec = (time_t)left;
	wait.tv_nsec = (long)((left - (double)wait.tv_sec) * 1e9);
	while (nanosleep(&wait, &wait) != 0 && errno == EINTR)
		;
}

static short port_script_axis(double value)
{
	double scaled = value * 32767.0;
	return (short)(scaled < 0 ? scaled - 0.5 : scaled + 0.5);
}

static void PORT_HOST_CALL port_script_before_read(int port);

static void port_script_apply(struct port_script_state *state, const struct port_script_step *step)
{
	int button = step->action == PORT_SCRIPT_DOWN || step->action == PORT_SCRIPT_UP || step->action == PORT_SCRIPT_TAP;
	int analog = button ? port_script_buttons[step->button].analog : -1;
	unsigned short bit = button ? port_script_buttons[step->button].bit : 0;
	switch (step->action)
	{
	case PORT_SCRIPT_DOWN:
	case PORT_SCRIPT_TAP:
		if (analog >= 0)
			state->analog[analog] = (unsigned char)(step->x * 255.0 + 0.5);
		else if (step->x > 0)
			state->buttons |= bit;
		else
			state->buttons &= (unsigned short)~bit;
		break;
	case PORT_SCRIPT_UP:
		if (analog >= 0)
			state->analog[analog] = 0;
		else
			state->buttons &= (unsigned short)~bit;
		break;
	case PORT_SCRIPT_STICK:
		state->sticks[step->stick * 2] = port_script_axis(step->x);
		state->sticks[step->stick * 2 + 1] = port_script_axis(step->y);
		break;
	case PORT_SCRIPT_RELEASE:
		state->buttons = 0;
		memset(state->analog, 0, sizeof(state->analog));
		memset(state->sticks, 0, sizeof(state->sticks));
		break;
	case PORT_SCRIPT_UNPLUG:
		if (state->plugged)
			port_gamepad_disconnect(PORT_SCRIPT_PORT); /* also drops the call before a read */
		state->plugged = 0;
		break;
	case PORT_SCRIPT_PLUG:
		if (!state->plugged)
		{
			port_gamepad_connect(PORT_SCRIPT_PORT);
			port_gamepad_port_calls(PORT_SCRIPT_PORT, port_script_before_read);
		}
		state->plugged = 1;
		break;
	}
}

static void port_script_describe(const struct port_script_step *step, char *text, size_t size)
{
	switch (step->action)
	{
	case PORT_SCRIPT_DOWN:
		if (port_script_buttons[step->button].analog >= 0 && step->x < 1)
			snprintf(text, size, "%s down %.2f", port_script_buttons[step->button].name, step->x);
		else
			snprintf(text, size, "%s down", port_script_buttons[step->button].name);
		break;
	case PORT_SCRIPT_UP:
		snprintf(text, size, "%s up", port_script_buttons[step->button].name);
		break;
	case PORT_SCRIPT_TAP:
		snprintf(text, size, "%s tap (down for one read of the game)", port_script_buttons[step->button].name);
		break;
	case PORT_SCRIPT_STICK:
		snprintf(text, size, "%s stick %.2f %.2f", step->stick ? "right" : "left", step->x, step->y);
		break;
	case PORT_SCRIPT_RELEASE:
		snprintf(text, size, "release");
		break;
	case PORT_SCRIPT_UNPLUG:
		snprintf(text, size, "unplug");
		break;
	case PORT_SCRIPT_PLUG:
		snprintf(text, size, "plug");
		break;
	}
}

static void port_script_send(const struct port_script_state *state)
{
	if (state->plugged)
		port_gamepad_set_state(PORT_SCRIPT_PORT, state->buttons, state->analog, state->sticks[0],
			state->sticks[1], state->sticks[2], state->sticks[3]);
}

/* the steps whose time waited for a step just made get it (and the steps
   that wait on those, when on the same clock) */
static void port_script_resolve(struct port_script *script)
{
	int changed = 1, i;
	while (changed)
	{
		changed = 0;
		for (i = port_script_first; i < script->count; i++)
		{
			struct port_script_step *step = &script->steps[i];
			const struct port_script_step *a;
			if (step->resolved)
				continue;
			a = &script->steps[step->anchor];
			if (a->resolved && a->clock == step->clock)
				step->at = a->at + step->offset;
			else if (a->made)
				step->at = (step->clock == PORT_SCRIPT_SECONDS ? a->made_seconds : a->made_reads) + step->offset;
			else
				continue;
			step->resolved = 1;
			changed = 1;
		}
	}
}

/* the first step of a clock still to be made whose time is known, by
   time and then the file's order; -1 when there is none */
static int port_script_next(const struct port_script *script, int clock)
{
	int i, best = -1;
	for (i = port_script_first; i < script->count; i++)
	{
		const struct port_script_step *step = &script->steps[i];
		if (step->made || !step->resolved || step->clock != clock)
			continue;
		if (best < 0 || step->at < script->steps[best].at)
			best = i;
	}
	return best;
}

/* whether a step still to be made waits on the game's reads: timed in
   reads, or its time not known yet */
static int port_script_waits_on_reads(const struct port_script *script)
{
	int i;
	for (i = port_script_first; i < script->count; i++)
		if (!script->steps[i].made && (!script->steps[i].resolved || script->steps[i].clock != PORT_SCRIPT_SECONDS))
			return 1;
	return 0;
}

/* the steps of one clock that are due (seconds: their time has come;
   reads: the game has read the gamepad that many times, only just before
   a read), a time's steps together as one state. The lock is held. */
static void port_script_make_due(struct port_script *script, int clock, int before_read)
{
	for (;;)
	{
		int next = port_script_next(script, clock), i, has_tap = 0;
		double at, now = port_script_now();
		if (next < 0)
			return;
		at = script->steps[next].at;
		if (clock == PORT_SCRIPT_SECONDS ? now < at : !before_read || (double)port_script_reads < at)
			return;
		for (i = next; i < script->count; i++)
			if (!script->steps[i].made && script->steps[i].resolved && script->steps[i].clock == clock &&
				script->steps[i].at == at && script->steps[i].action == PORT_SCRIPT_TAP)
				has_tap = 1;
		/* a tap waits for the last one to be pressed, released and read */
		if (has_tap && (port_script_taps_down || port_script_release_unread))
			return;
		for (i = next; i < script->count; i++)
		{
			struct port_script_step *step = &script->steps[i];
			char what[96];
			int b;
			if (step->made || !step->resolved || step->clock != clock || step->at != at)
				continue;
			port_script_apply(&port_script_pad, step);
			port_script_describe(step, what, sizeof(what));
			if (clock == PORT_SCRIPT_READS)
				fprintf(stderr, "port runtime: gamepad script: %.2f s (line %d, read %lu): %s\n", now, step->line,
					port_script_reads + 1, what);
			else
				fprintf(stderr, "port runtime: gamepad script: %.2f s (line %d): %s\n", now, step->line, what);
			step->made = 1;
			step->made_seconds = now;
			step->made_reads = (double)port_script_reads;
			/* an up or a release of a tapped button ends its tap */
			if (step->action == PORT_SCRIPT_TAP && !port_script_tapped[step->button])
			{
				port_script_tapped[step->button] = step->line;
				port_script_taps_down++;
			}
			else if ((step->action == PORT_SCRIPT_UP && port_script_tapped[step->button]) ||
				step->action == PORT_SCRIPT_RELEASE)
				for (b = 0; b < PORT_SCRIPT_BUTTONS; b++)
					if (port_script_tapped[b] && (step->action == PORT_SCRIPT_RELEASE || b == step->button))
					{
						port_script_tapped[b] = 0;
						port_script_taps_down--;
					}
		}
		while (port_script_first < script->count && script->steps[port_script_first].made)
			port_script_first++;
		port_script_resolve(script);
		port_script_send(&port_script_pad);
	}
}

/* the taps' part of each look: a tap's button goes up once the game has
   read the state with it down, and its release is what the game must read
   next. The lock is held. */
static void port_script_taps(void)
{
	int b;
	if (port_script_taps_down && port_gamepad_state_read(PORT_SCRIPT_PORT))
	{
		for (b = 0; b < PORT_SCRIPT_BUTTONS; b++)
		{
			struct port_script_step up;
			if (!port_script_tapped[b])
				continue;
			memset(&up, 0, sizeof(up));
			up.action = PORT_SCRIPT_UP;
			up.button = b;
			port_script_apply(&port_script_pad, &up);
			fprintf(stderr, "port runtime: gamepad script: %.2f s (line %d): %s up (read by the game)\n",
				port_script_now(), port_script_tapped[b], port_script_buttons[b].name);
			port_script_tapped[b] = 0;
		}
		port_script_taps_down = 0;
		port_script_release_unread = 1;
		port_script_send(&port_script_pad);
	}
	else if (port_script_release_unread && port_gamepad_state_read(PORT_SCRIPT_PORT))
		port_script_release_unread = 0;
}

/* the runtime's call before each of the game's reads of the port
   (port_gamepad_port_calls), on the game's thread: a tap read once goes
   up before this read, and the steps due by now, those timed in reads
   among them, are made so this read sees them */
static void PORT_HOST_CALL port_script_before_read(int port)
{
	(void)port;
	pthread_mutex_lock(&port_script_lock);
	port_script_taps();
	port_script_make_due(&port_script_running, PORT_SCRIPT_SECONDS, 1);
	port_script_make_due(&port_script_running, PORT_SCRIPT_READS, 1);
	port_script_reads++;
	pthread_mutex_unlock(&port_script_lock);
}

static void *port_script_thread(void *unused)
{
	struct port_script *script = &port_script_running;
	double next_follow = 0;
	(void)unused;
	for (;;)
	{
		double now, wake;
		int next, ended;
		char *added = NULL;
		long added_size = 0;
		/* a followed file's bytes since the last whole line, read before
		   the lock is taken (the game's reads take it too) */
		if (port_script_follow && port_script_now() >= next_follow)
			added = port_script_load(port_script_path, port_script_offset, &added_size, 0);
		pthread_mutex_lock(&port_script_lock);
		now = port_script_now();
		if (added)
		{
			/* the lines added since: a +TIME counts from now */
			int before = script->count;
			long used = 0;
			script->previous = -1;
			script->base_seconds = now;
			script->base_reads = (double)port_script_reads;
			port_script_take_text(script, port_script_path, added, added_size, &used, &port_script_lines, 1);
			port_script_offset += used;
			if (script->count > before)
				fprintf(stderr, "port runtime: gamepad script: %.2f s: %d more steps read (up to line %d)\n", now,
					script->count - before, port_script_lines);
			free(added);
		}
		if (port_script_follow && now >= next_follow)
			next_follow = now + PORT_SCRIPT_FOLLOW_POLL;
		port_script_taps();
		port_script_make_due(script, PORT_SCRIPT_SECONDS, 0);
		/* when to look again: at the next step in seconds (soon when it is
		   due but waits for a tap before it); every 2 ms while a tap waits
		   for the game's read, every 10 ms while a step waits on the reads
		   (one in reads, or one whose time comes when another is made: the
		   game's call before a read makes those, so this is only the
		   thread's own look) */
		next = port_script_next(script, PORT_SCRIPT_SECONDS);
		now = port_script_now();
		wake = next >= 0 ? script->steps[next].at : now + 3600.0;
		if (wake <= now || port_script_taps_down || port_script_release_unread)
			wake = wake > now && wake < now + PORT_SCRIPT_POLL ? wake : now + PORT_SCRIPT_POLL;
		else if (port_script_waits_on_reads(script) && wake > now + PORT_SCRIPT_READS_POLL)
			wake = now + PORT_SCRIPT_READS_POLL;
		if (port_script_follow && wake > next_follow)
			wake = next_follow;
		ended = !port_script_follow && port_script_first >= script->count && !port_script_taps_down;
		pthread_mutex_unlock(&port_script_lock);
		if (ended)
			break;
		port_script_sleep_until(wake);
	}
	fprintf(stderr, "port runtime: gamepad script: %.2f s: the script ended (%d steps); the gamepad stays %s\n",
		port_script_now(), script->count, port_script_pad.plugged ? "plugged in" : "out");
	return NULL;
}

static pthread_once_t port_script_once = PTHREAD_ONCE_INIT;

static void port_script_start_once(void)
{
	pthread_t thread;
	pthread_attr_t attributes;
	int lines;
	const char *follow = getenv("HALO2_PORT_GAMEPAD_SCRIPT_FOLLOW");
	/* a copy of the file's name: the thread reads the file again by it,
	   and host code may change the environment while the game runs (on
	   Windows that frees the old value) */
	size_t length = strlen(port_script_asked) + 1;
	char *copy = (char *)malloc(length);
	if (copy)
		memcpy(copy, port_script_asked, length);
	port_script_path = copy ? copy : port_script_asked;
	clock_gettime(CLOCK_MONOTONIC, &port_script_start_time);
	port_script_follow = follow && *follow && strcmp(follow, "0") != 0;
	pthread_mutex_lock(&port_script_lock);
	/* a followed file's last line without its end of line waits for it */
	lines = port_script_read(port_script_path, &port_script_running, port_script_follow, &port_script_offset,
		&port_script_lines);
	if (lines < 0)
	{
		port_script_started_port = -1;
		pthread_mutex_unlock(&port_script_lock);
		return;
	}
	port_script_started_port = PORT_SCRIPT_PORT;
	memset(&port_script_pad, 0, sizeof(port_script_pad));
	port_script_pad.plugged = 1;
	fprintf(stderr, "port runtime: gamepad script: %s: %d lines, %d steps; a gamepad in the first port%s\n",
		port_script_path, lines, port_script_running.count, port_script_follow ? "; the file is followed" : "");
	port_gamepad_connect(PORT_SCRIPT_PORT);
	port_gamepad_port_calls(PORT_SCRIPT_PORT, port_script_before_read);
	pthread_mutex_unlock(&port_script_lock);
	pthread_attr_init(&attributes);
	pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED);
	if (pthread_create(&thread, &attributes, port_script_thread, NULL) != 0)
		fprintf(stderr, "port runtime: gamepad script: no thread for it; only the steps timed in reads are made\n");
	pthread_attr_destroy(&attributes);
}

int PORT_HOST_CALL port_gamepad_script_port(void)
{
	const char *path;
	FILE *file;
	int started = port_script_started_port;
	if (started != PORT_SCRIPT_NOT_STARTED)
		return started;
	/* before the start: the file tested as the script's read opens it */
	path = getenv("HALO2_PORT_GAMEPAD_SCRIPT");
	file = path && *path ? fopen(path, "rb") : NULL;
	if (!file)
		return -1;
	fclose(file);
	return PORT_SCRIPT_PORT;
}

int port_gamepad_script_start(void)
{
	const char *path = getenv("HALO2_PORT_GAMEPAD_SCRIPT");
	if (!path || !*path)
		return 0;
	port_script_asked = path;
	pthread_once(&port_script_once, port_script_start_once);
	return 1;
}

int PORT_HOST_CALL port_gamepad_script_check(const char *path)
{
	struct port_script script;
	long used;
	int line;
	int lines = port_script_read(path, &script, 0, &used, &line);
	free(script.steps);
	return lines < 0 ? -1 : script.count;
}
