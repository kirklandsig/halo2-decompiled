/* port/runtime/gamepad_script.c: a scripted gamepad for runs with no input
   device (a headless run, a test). With HALO2_PORT_GAMEPAD_SCRIPT naming a
   plain-text file, the game's XInitDevices starts the script in place of
   the event-device search (gamepad_evdev.c): a gamepad is plugged into the
   first port at once, and its buttons and sticks change at the times the
   file gives, through the same slot calls a host backend uses (input.c).

   The file: one step per line; a '#' starts a comment; blank lines are
   skipped. Each step is a time and an action:

       TIME press BUTTON [HOLD]     down at TIME, up HOLD seconds later
                                    (default 0.5)
       TIME down BUTTON [AMOUNT]    held from TIME; AMOUNT 0 to 1 for an
                                    analog button (default 1, fully down)
       TIME up BUTTON
       TIME tap BUTTON              down at TIME, up as soon as the game has
                                    read the gamepad with it down (its next
                                    XInputGetState of the port), so the
                                    game sees exactly one press at any
                                    frame time
       TIME stick left|right X Y    a stick's position, X and Y from -1 to 1,
                                    right and up positive; it stays there
                                    until the next stick step
       TIME release                 every button up, both sticks centred
       TIME unplug                  the gamepad taken out of the port
       TIME plug                    and put back (with its last state)

   TIME is in seconds after the script starts (the game's XInitDevices,
   early in its start-up), or +SECONDS after the previous step's time.
   Steps run in the order of their times (a press's release is a step of
   its own, so presses may overlap); steps at one time reach the game
   together, as one state. Taps come one at a time: the steps at a time
   that has a tap wait, while an earlier tap's button is still down or its
   release has not been read yet, so two taps never merge into one press
   (other steps do not wait; a later step's time stays the file's). BUTTON is one of the game's own button names,
   the text parser's list (user_interface_text_parser.cpp), in the order
   the game numbers them: a-button, b-button, x-button, y-button,
   black-button, white-button, left-trigger, right-trigger (analog),
   dpad-up, dpad-down, dpad-left, dpad-right, start-button, back-button,
   left-thumb, right-thumb (digital). The state is in the game's terms
   (host_input.h): analog buttons 0 to 255 by index, digital buttons by
   bit (dpad up 0x01 ... right thumb 0x80), sticks -32767 to 32767 with y
   up.

   A line the script cannot read is reported on the standard error with
   its number and left out; the rest still runs. Each step is written to
   the standard error as it is made ("port runtime: gamepad script: ..."),
   with its time and line, so a run's log shows what the game was given
   and when (a tap's release as "BUTTON up (read by the game)"). After
   the last step, and the last tap's release, the gamepad stays plugged in
   with its last state.

   The script owns the first port from the start of the program: while
   HALO2_PORT_GAMEPAD_SCRIPT is set, port_gamepad_claim never hands that
   port to another source (the window's keyboard and mouse, which claims
   a port at the game's first frame, before XInitDevices), which gets the
   next free one. A file that cannot be read is reported, and no gamepad is
   plugged in (the event devices are not searched either). */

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

struct port_script_step
{
	double at;       /* seconds after the script's start */
	int order;       /* the step's place in the file, for equal times */
	int line;
	enum port_script_action action;
	int button;      /* index into port_script_buttons */
	int stick;       /* 0 left, 1 right */
	double x, y;     /* a stick's position, or a button's amount in x */
};

struct port_script
{
	struct port_script_step *steps;
	int count;
	int capacity;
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

static int port_script_button(const char *word)
{
	int i;
	for (i = 0; word && i < PORT_SCRIPT_BUTTONS; i++)
		if (strcmp(word, port_script_buttons[i].name) == 0)
			return i;
	return -1;
}

/* reads one line's words into a step (two for a press); the number of
   steps it gave, or 0 with *problem set */
static int port_script_parse_line(char *text, double *previous, struct port_script_step *steps,
	const char **problem, const char **word_at)
{
	char *words[8];
	int count = 0, extra;
	char *save = NULL, *word;
	double at;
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
	if (words[0][0] == '+')
	{
		if (!port_script_number(words[0] + 1, &at) || at < 0)
		{
			*problem = "not a time";
			*word_at = words[0];
			return 0;
		}
		at += *previous;
	}
	else if (!port_script_number(words[0], &at) || at < 0)
	{
		*problem = "not a time";
		*word_at = words[0];
		return 0;
	}
	if (count < 2)
	{
		*problem = "no action";
		return 0;
	}
	memset(step, 0, sizeof(*step));
	step->at = at;
	extra = count - 2;
	if (strcmp(words[1], "press") == 0 || strcmp(words[1], "down") == 0)
	{
		int press = words[1][0] == 'p';
		double value = press ? PORT_SCRIPT_DEFAULT_HOLD : 1.0;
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
		if (extra == 2 && (!port_script_number(words[3], &value) ||
			(press ? value <= 0 : value < 0 || value > 1)))
		{
			*problem = press ? "the hold time is not a number above 0" : "the amount is not a number from 0 to 1";
			*word_at = words[3];
			return 0;
		}
		step->action = PORT_SCRIPT_DOWN;
		step->x = press ? 1.0 : value;
		*previous = at;
		if (!press)
			return 1;
		steps[1] = *step;
		steps[1].action = PORT_SCRIPT_UP;
		steps[1].at = at + value;
		return 2;
	}
	if (strcmp(words[1], "tap") == 0)
	{
		if (extra != 1)
		{
			*problem = "tap takes a button";
			return 0;
		}
		step->button = port_script_button(words[2]);
		if (step->button < 0)
		{
			*problem = "not one of the game's button names";
			*word_at = words[2];
			return 0;
		}
		step->action = PORT_SCRIPT_TAP;
		step->x = 1.0;
		*previous = at;
		return 1;
	}
	if (strcmp(words[1], "up") == 0)
	{
		if (extra != 1)
		{
			*problem = "up takes a button";
			return 0;
		}
		step->button = port_script_button(words[2]);
		if (step->button < 0)
		{
			*problem = "not one of the game's button names";
			*word_at = words[2];
			return 0;
		}
		step->action = PORT_SCRIPT_UP;
		*previous = at;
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
		*previous = at;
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
		*previous = at;
		return 1;
	}
	*problem = "not an action (press, down, up, tap, stick, release, unplug, plug)";
	*word_at = words[1];
	return 0;
}

static int port_script_compare(const void *a, const void *b)
{
	const struct port_script_step *x = (const struct port_script_step *)a;
	const struct port_script_step *y = (const struct port_script_step *)b;
	if (x->at != y->at)
		return x->at < y->at ? -1 : 1;
	return x->order < y->order ? -1 : x->order > y->order;
}

/* reads a script file into steps in time order; the number of lines read
   as steps, or -1 when the file cannot be read (both reported) */
static int port_script_read(const char *path, struct port_script *script)
{
	char text[PORT_SCRIPT_LINE];
	FILE *file;
	int line = 0, lines = 0;
	double previous = 0;
	memset(script, 0, sizeof(*script));
	file = path ? fopen(path, "r") : NULL;
	if (!file)
	{
		fprintf(stderr, "port runtime: gamepad script: %s cannot be read (%s); no gamepad plugged in\n",
			path ? path : "(none)", strerror(errno));
		return -1;
	}
	while (fgets(text, sizeof(text), file))
	{
		struct port_script_step steps[2];
		const char *problem, *word;
		size_t length = strlen(text);
		int n, i;
		line++;
		if (length == sizeof(text) - 1 && text[length - 1] != '\n')
		{
			int c;
			while ((c = fgetc(file)) != EOF && c != '\n')
				;
			port_script_report(path, line, "longer than the script reads", NULL);
			continue;
		}
		n = port_script_parse_line(text, &previous, steps, &problem, &word);
		if (n < 0)
			continue;
		if (n == 0)
		{
			port_script_report(path, line, problem, word);
			continue;
		}
		for (i = 0; i < n; i++)
		{
			steps[i].line = line;
			if (port_script_add(script, &steps[i]) != 0)
			{
				port_script_report(path, line, "no memory for it", NULL);
				break;
			}
		}
		lines++;
	}
	fclose(file);
	/* qsort is not stable; the file's order breaks ties */
	if (script->count > 1)
		qsort(script->steps, (size_t)script->count, sizeof(script->steps[0]), port_script_compare);
	return lines;
}

/* ---- running it ---- */

static struct port_script port_script_running;
static const char *port_script_path;
static struct timespec port_script_start_time;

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

struct port_script_state
{
	unsigned short buttons;
	unsigned char analog[8];
	short sticks[4];
	int plugged;
};

static short port_script_axis(double value)
{
	double scaled = value * 32767.0;
	return (short)(scaled < 0 ? scaled - 0.5 : scaled + 0.5);
}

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
			port_gamepad_disconnect(PORT_SCRIPT_PORT);
		state->plugged = 0;
		break;
	case PORT_SCRIPT_PLUG:
		if (!state->plugged)
			port_gamepad_connect(PORT_SCRIPT_PORT);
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
		snprintf(text, size, "%s tap (down until the game reads it)", port_script_buttons[step->button].name);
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

/* how often a tap's wait looks for the game's read */
#define PORT_SCRIPT_TAP_POLL 0.002

static void *port_script_thread(void *unused)
{
	struct port_script *script = &port_script_running;
	struct port_script_state state;
	/* the taps: the steps of the buttons still down until the game's read
	   (by button), and whether the release of the last ones waits for a
	   read too (a next tap waits for it) */
	const struct port_script_step *tapped[PORT_SCRIPT_BUTTONS];
	int taps_down = 0, release_unread = 0;
	int i = 0, b;
	(void)unused;
	memset(&state, 0, sizeof(state));
	memset(tapped, 0, sizeof(tapped));
	state.plugged = 1;
	while (i < script->count || taps_down)
	{
		double at;
		int j, has_tap = 0;
		/* a tap's button goes up once the game has read the state with it
		   down; then its release is what the game must read next */
		if (taps_down && port_gamepad_state_read(PORT_SCRIPT_PORT))
		{
			for (b = 0; b < PORT_SCRIPT_BUTTONS; b++)
			{
				struct port_script_step up;
				if (!tapped[b])
					continue;
				memset(&up, 0, sizeof(up));
				up.action = PORT_SCRIPT_UP;
				up.button = b;
				port_script_apply(&state, &up);
				fprintf(stderr, "port runtime: gamepad script: %.2f s (line %d): %s up (read by the game)\n",
					port_script_now(), tapped[b]->line, port_script_buttons[b].name);
				tapped[b] = NULL;
			}
			taps_down = 0;
			release_unread = 1;
			port_script_send(&state);
			continue;
		}
		if (release_unread && port_gamepad_state_read(PORT_SCRIPT_PORT))
			release_unread = 0;
		if (i >= script->count)
		{
			port_script_sleep_until(port_script_now() + PORT_SCRIPT_TAP_POLL);
			continue;
		}
		at = script->steps[i].at;
		for (j = i; j < script->count && script->steps[j].at == at; j++)
			if (script->steps[j].action == PORT_SCRIPT_TAP)
				has_tap = 1;
		/* a tap waits for the last one to be pressed, released and read;
		   other steps wait only for their time */
		if (has_tap && (taps_down || release_unread))
		{
			port_script_sleep_until(port_script_now() + PORT_SCRIPT_TAP_POLL);
			continue;
		}
		if (taps_down && port_script_now() < at)
		{
			double step = at - port_script_now();
			port_script_sleep_until(port_script_now() + (step < PORT_SCRIPT_TAP_POLL ? step : PORT_SCRIPT_TAP_POLL));
			continue;
		}
		port_script_sleep_until(at);
		/* every step at this time, then one state for the game */
		for (; i < script->count && script->steps[i].at == at; i++)
		{
			const struct port_script_step *step = &script->steps[i];
			char what[96];
			port_script_apply(&state, step);
			port_script_describe(step, what, sizeof(what));
			fprintf(stderr, "port runtime: gamepad script: %.2f s (line %d): %s\n", port_script_now(),
				step->line, what);
			/* an up or a release of a tapped button ends its tap */
			if (step->action == PORT_SCRIPT_TAP && !tapped[step->button])
			{
				tapped[step->button] = step;
				taps_down++;
			}
			else if ((step->action == PORT_SCRIPT_UP && tapped[step->button]) || step->action == PORT_SCRIPT_RELEASE)
				for (b = 0; b < PORT_SCRIPT_BUTTONS; b++)
					if (tapped[b] && (step->action == PORT_SCRIPT_RELEASE || b == step->button))
					{
						tapped[b] = NULL;
						taps_down--;
					}
		}
		port_script_send(&state);
	}
	fprintf(stderr, "port runtime: gamepad script: %.2f s: the script ended (%d steps); the gamepad stays %s\n",
		port_script_now(), script->count, state.plugged ? "plugged in" : "out");
	return NULL;
}

static pthread_once_t port_script_once = PTHREAD_ONCE_INIT;

static void port_script_start_once(void)
{
	pthread_t thread;
	pthread_attr_t attributes;
	int lines;
	clock_gettime(CLOCK_MONOTONIC, &port_script_start_time);
	lines = port_script_read(port_script_path, &port_script_running);
	if (lines < 0)
		return;
	fprintf(stderr, "port runtime: gamepad script: %s: %d lines, %d steps; a gamepad in the first port\n",
		port_script_path, lines, port_script_running.count);
	port_gamepad_connect(PORT_SCRIPT_PORT);
	pthread_attr_init(&attributes);
	pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED);
	if (pthread_create(&thread, &attributes, port_script_thread, NULL) != 0)
		fprintf(stderr, "port runtime: gamepad script: no thread for it; the gamepad keeps its first state\n");
	pthread_attr_destroy(&attributes);
}

int port_gamepad_script_port(void)
{
	const char *path = getenv("HALO2_PORT_GAMEPAD_SCRIPT");
	return path && *path ? PORT_SCRIPT_PORT : -1;
}

int port_gamepad_script_start(void)
{
	const char *path = getenv("HALO2_PORT_GAMEPAD_SCRIPT");
	if (!path || !*path)
		return 0;
	port_script_path = path;
	pthread_once(&port_script_once, port_script_start_once);
	return 1;
}

int PORT_HOST_CALL port_gamepad_script_check(const char *path)
{
	struct port_script script;
	int lines = port_script_read(path, &script);
	free(script.steps);
	return lines < 0 ? -1 : script.count;
}
