/* port/online/menu_pad.c: up to four gamepads that a script outside the
   program presses while the program runs. menu_planner.py drives the whole game
   through its menus with them. Each press comes when the script decides, from
   what the copy shows; the runtime's scripted gamepad
   (port/runtime/gamepad_script.c) can follow added lines too. With presses
   timed from the start, a slow copy can get one before its screen is there.
   Without the setting PORT_ONLINE_MENU_PAD this file does nothing.

   Start at menu_pad_thread, which reads the commands. Follow a command
   through menu_pad_whole_line. For taps and steering, menu_pad_before_read
   runs on the game's thread and advances the gamepad before each read.

   With PORT_ONLINE_MENU_PAD naming a file, a thread plugs one gamepad into the
   runtime's first free port at the start and reads the file from the
   beginning, including lines added later. Between polls it sleeps for 50 ms, or 10 ms if it
   saves a steer command in the previous two seconds. A press or tap
   can delay the next poll. The file may not exist yet.
   The presses are made one after another, in the file's order, whichever
   gamepad each is on:

       press BUTTON HOLD      down at once, up HOLD seconds later
       tap BUTTON             down for one of the game's reads of the
                              gamepad (two for an analog button), then up
                              for one more before the next line
       tap BUTTON BUTTON ...  (up to four) each down in turn for its reads,
                              the next one going down at the very read the
                              one before it is let go. Consecutive repeats
                              keep the same button down. Then up for one more
       steer READS [BUTTON ...] [left X Y] [right X Y]
                              the whole gamepad at once, for a player in a
                              map: from the game's next read the buttons named
                              are down and the sticks stand at X and Y (-1 to
                              1, up and right positive) for READS (1 to 1000) of its
                              reads, then everything is let go. The line does
                              not wait: the next steer line takes its place at
                              once. So a script that steers a player from what
                              the copy's memory shows can write one a frame,
                              and a player whose script stops writing stands
                              still
       end                    the program ends itself, the way the host's
                              Ctrl+C ends it (the runtime's
                              port_host_interrupt): for a copy that the script
                              must not signal (a Windows program under Wine)

       pad N LINE             any of the lines above but "end", on gamepad N, 1
                              to 4; without "pad N" a line is the first
                              gamepad's
       pad N plug             plugs it in and presses nothing. A gamepad is
                              plugged in by its first line too, and those
                              before it first, each into the next free port, as
                              a guest's gamepad is

   BUTTON is one of the names in menu_pad_buttons below. A press or a tap
   ends any steering on its gamepad. Each press, release or whole tap goes
   to standard error as "port online: pad: ..." with its time from the start.
   The reader reports invalid lines. By the time it detects an error, it
   may already have plugged in a gamepad or canceled its steering.

   Why there are taps. The game's menus take a held dpad direction again once it
   has been down 250 ms (controller_button_pressed_or_held). On a slow copy a hold
   of 0.8 s moved two or three items, and a list that wraps round then ends on
   an item that looks like a lost move. A tap of two buttons is for a move and a
   choice together: the system link browser can take its focus back to the first
   item when its list of games changes, which at slow frames often came
   between a tap of the dpad and one of A in the next line.

   How the reads are counted. The runtime calls menu_pad_before_read before each
   of the game's reads. It also calls it when checking which gamepad takes first
   place. Both calls count. That is the hook of a backend that reads its devices when
   asked, so taps and steer lines need HALO2_PORT_GAMEPADS=0, which turns off
   the device search. Otherwise each button in a tap is pressed for 0.1 s.
   Steer lines are ignored with one warning. A tap that counts reads has
   30 s to finish. If no read starts it, each button is pressed for 0.1 s
   instead. If it starts but does not finish, the gamepad is released.
   With the setting the reads are counted from the start (menu_pad_reads;
   menu_copies.py reads it for the copy's frame times).

   Host code, through the runtime's backend calls (port/runtime/host_input.h),
   as a host input device would press the buttons. */

#ifndef _WIN32
#define _GNU_SOURCE
#endif
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "../runtime/host_faults.h"
#include "../runtime/host_input.h"
#include "../runtime/host_settings.h"

#define MENU_PAD_POLL_SECONDS 0.05
#define MENU_PAD_STEER_POLL_SECONDS 0.01 /* while steer lines come: to catch a line before the next frame */
#define MENU_PAD_TAP_POLL_SECONDS 0.005
#define MENU_PAD_STEER_REST 2.0          /* so long after the last of them */
#define MENU_PAD_STEER_MAX_READS 1000
#define MENU_PAD_LINE 256      /* room for a line, its end included */
#define MENU_PAD_TAP_WAIT 30.0 /* seconds a tap waits for the game's reads */

struct menu_pad_button
{
	const char *name;
	int analog;          /* the analog button's index, or -1 */
	unsigned short bits; /* the digital button's bit */
};

/* the game's names, in its own order (analog first, then digital) */
static const struct menu_pad_button menu_pad_buttons[] = {
	{"a-button", 0, 0}, {"b-button", 1, 0}, {"x-button", 2, 0}, {"y-button", 3, 0},
	{"black-button", 4, 0}, {"white-button", 5, 0}, {"left-trigger", 6, 0}, {"right-trigger", 7, 0},
	{"dpad-up", -1, 0x01}, {"dpad-down", -1, 0x02}, {"dpad-left", -1, 0x04}, {"dpad-right", -1, 0x08},
	{"start-button", -1, 0x10}, {"back-button", -1, 0x20}, {"left-thumb", -1, 0x40},
	{"right-thumb", -1, 0x80},
};

static char menu_pad_file[1024];
static struct timespec menu_pad_start;

static double menu_pad_now(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (double)(t.tv_sec - menu_pad_start.tv_sec) + (double)(t.tv_nsec - menu_pad_start.tv_nsec) / 1e9;
}

static void menu_pad_sleep(double seconds)
{
	struct timespec t;
	if (seconds <= 0)
		return;
	t.tv_sec = (time_t)seconds;
	t.tv_nsec = (long)((seconds - (double)t.tv_sec) * 1e9);
	while (nanosleep(&t, &t) != 0 && errno == EINTR)
		;
}

/* the states of a tap; "left" is the field of struct menu_pad */
enum
{
	MENU_PAD_IDLE,
	MENU_PAD_PENDING, /* asked for: down at the game's next read */
	MENU_PAD_DOWN,    /* down; left more reads see it down */
	MENU_PAD_UP       /* up; left more reads see it up */
};
#define MENU_PAD_TAP_MOST 4
#define MENU_PADS 4

struct menu_pad_steer_state
{
	unsigned char analog[8];
	unsigned short bits;
	short sticks[4]; /* left x and y, right x and y */
};

/* one gamepad: a tap's state, moved on by the game's thread in
   menu_pad_before_read, and the steer line it holds, written by this
   file's thread and taken up by the game's at its next read, both under
   the lock */
struct menu_pad
{
	int port; /* -1: not plugged in */
	int state;
	int left;            /* further reads in the current state */
	const struct menu_pad_button *tap_buttons[MENU_PAD_TAP_MOST]; /* a tap's buttons, in turn */
	int tap_count;       /* how many */
	int tap_next;        /* the next one to go down */
	unsigned long reads; /* the game's reads of the port */
	struct menu_pad_steer_state steer;
	int steer_new;     /* a line not taken up yet */
	int steer_left;    /* reads it is held for still; -1: let go at the next read */
	double steer_last; /* when the last steer line was read */
	unsigned long steers; /* how many were */
};
static struct menu_pad menu_pads[MENU_PADS] = {{.port = -1}, {.port = -1}, {.port = -1}, {.port = -1}};
static pthread_mutex_t menu_pad_lock = PTHREAD_MUTEX_INITIALIZER;
static volatile unsigned long menu_pad_reads; /* calls before reads of the first gamepad, usually one a frame */
static double menu_pad_steer_last = -1e9;     /* when the last steer line of any gamepad was read */
static int menu_pad_taps;                     /* 1: taps count reads; -1: they cannot; 0: not asked yet */

/* one button down, or everything up */
static void menu_pad_set(int port, const struct menu_pad_button *button, int down)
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

/* the reads a tap holds a button down for */
static int menu_pad_reads_of(const struct menu_pad_button *button)
{
	return button->analog >= 0 ? 2 : 1;
}

/* on the game's thread, before a read: the newest steer line is set, or let
   go once it has been held for its reads */
static void menu_pad_steer_read(struct menu_pad *pad)
{
	if (pad->steer_left > 0)
	{
		if (pad->steer_new)
			port_gamepad_set_state(pad->port, pad->steer.bits, pad->steer.analog, pad->steer.sticks[0],
				pad->steer.sticks[1], pad->steer.sticks[2], pad->steer.sticks[3]);
		pad->steer_new = 0;
		if (--pad->steer_left == 0)
			pad->steer_left = -1; /* let go at the read after this one */
	}
	else if (pad->steer_left < 0)
	{
		pad->steer_left = 0;
		menu_pad_set(pad->port, NULL, 0);
	}
}

/* a steer line still held is let go: a press or a tap comes next */
static void menu_pad_steer_end(struct menu_pad *pad)
{
	pthread_mutex_lock(&menu_pad_lock);
	if (pad->steer_left != 0)
		menu_pad_set(pad->port, NULL, 0);
	pad->steer_left = pad->steer_new = 0;
	pthread_mutex_unlock(&menu_pad_lock);
}

/* Press the next button and count this read as the first one down. */
static void menu_pad_start_button(struct menu_pad *pad)
{
	const struct menu_pad_button *button = pad->tap_buttons[pad->tap_next++];
	menu_pad_set(pad->port, button, 1);
	pad->left = menu_pad_reads_of(button) - 1;
	pad->state = MENU_PAD_DOWN;
}

/* counts the game's reads of a gamepad and advances its taps and steering.
   Runs in the game's thread before XInputGetState reads a port and when
   the runtime checks which gamepad takes first place */
static void PORT_HOST_CALL menu_pad_before_read(int port)
{
	struct menu_pad *pad = 0;
	int i;
	pthread_mutex_lock(&menu_pad_lock);
	for (i = 0; i < MENU_PADS; i++)
		if (menu_pads[i].port == port)
			pad = &menu_pads[i];
	if (!pad)
	{
		pthread_mutex_unlock(&menu_pad_lock);
		return;
	}
	pad->reads++;
	if (pad == menu_pads)
		menu_pad_reads++;
	menu_pad_steer_read(pad);
	switch (pad->state)
	{
	case MENU_PAD_PENDING:
		menu_pad_start_button(pad);
		break;
	case MENU_PAD_DOWN:
		if (pad->left > 0)
		{
			pad->left--;
			break;
		}
		if (pad->tap_next < pad->tap_count)
		{
			/* the tap's next button, down at this read as the one before goes up */
			menu_pad_start_button(pad);
			break;
		}
		menu_pad_set(port, NULL, 0);
		pad->left = 1;
		pad->state = MENU_PAD_UP;
		break;
	case MENU_PAD_UP:
		if (--pad->left <= 0)
			pad->state = MENU_PAD_IDLE;
		break;
	}
	pthread_mutex_unlock(&menu_pad_lock);
}

/* Install the callback that counts reads from the start for menu_copies.py's
   frame times and advances taps and steering. Repeat on each file poll,
   plug, tap and steer because XInitDevices can replace the callback after
   the script thread starts. */
static void menu_pad_count_reads(void)
{
	port_gamepad_backend_calls(menu_pad_before_read, 0);
}

/* whether taps can count the game's reads (see the top of the file) */
static int menu_pad_taps_counted(void)
{
	if (menu_pad_taps == 0)
	{
		menu_pad_taps = port_setting_off("HALO2_PORT_GAMEPADS") ? 1 : -1;
		if (menu_pad_taps < 0)
			fprintf(stderr, "port online: pad: a device backend is on (HALO2_PORT_GAMEPADS is not 0); "
				"taps are 0.1 s presses\n");
	}
	return menu_pad_taps > 0;
}

/* the names of a tap's buttons, for its lines */
static void menu_pad_tap_names(char *out, size_t room, const struct menu_pad_button *const *buttons, int count)
{
	int i;
	out[0] = 0;
	for (i = 0; i < count; i++)
		snprintf(out + strlen(out), room - strlen(out), "%s%s", i ? ", " : "", buttons[i]->name);
}

/* what a line about a gamepad begins with: nothing for the first */
static const char *menu_pad_who(const struct menu_pad *pad)
{
	static const char *const names[MENU_PADS] = {"", "pad 2: ", "pad 3: ", "pad 4: "};
	return names[pad - menu_pads];
}

/* each button in turn for a tenth of a second: a tap where the reads cannot
   be counted */
static void menu_pad_press_each(int port, const struct menu_pad_button *const *buttons, int count)
{
	int i;
	for (i = 0; i < count; i++)
	{
		menu_pad_set(port, buttons[i], 1);
		menu_pad_sleep(0.1);
	}
	menu_pad_set(port, buttons[count - 1], 0);
}

/* Queue a tap for the game's next reads and wait up to MENU_PAD_TAP_WAIT
   seconds. Store the number of reads during the wait in *reads.
   Return the state before resetting it to idle. MENU_PAD_IDLE means the
   tap finished. MENU_PAD_PENDING means no read started it. MENU_PAD_DOWN
   or MENU_PAD_UP means the wait expired partway through the tap. */
static int menu_pad_tap_by_reads(struct menu_pad *pad, const struct menu_pad_button *const *buttons, int count, unsigned long *reads)
{
	double start = menu_pad_now();
	int i, state;
	menu_pad_count_reads();
	pthread_mutex_lock(&menu_pad_lock);
	*reads = pad->reads;
	for (i = 0; i < count; i++)
		pad->tap_buttons[i] = buttons[i];
	pad->tap_count = count;
	pad->tap_next = 0;
	pad->state = MENU_PAD_PENDING;
	while (pad->state != MENU_PAD_IDLE && menu_pad_now() - start < MENU_PAD_TAP_WAIT)
	{
		pthread_mutex_unlock(&menu_pad_lock);
		menu_pad_sleep(MENU_PAD_TAP_POLL_SECONDS);
		pthread_mutex_lock(&menu_pad_lock);
	}
	state = pad->state;
	pad->state = MENU_PAD_IDLE;
	*reads = pad->reads - *reads;
	pthread_mutex_unlock(&menu_pad_lock);
	return state;
}

/* Tap one button or several in turn and wait for the tap to finish.
   If the game stops reading partway through, release the gamepad and
   return. See the top of the file for the timed fallback. */
static void menu_pad_tap(struct menu_pad *pad, const struct menu_pad_button *const *buttons, int count)
{
	const char *who = menu_pad_who(pad);
	double start = menu_pad_now();
	unsigned long reads;
	char names[MENU_PAD_LINE];
	int i, down = 0, state;
	menu_pad_tap_names(names, sizeof(names), buttons, count);
	if (!menu_pad_taps_counted())
	{
		menu_pad_press_each(pad->port, buttons, count);
		fprintf(stderr, "port online: pad: %s%s pressed for 0.1 s each at %.2f s\n", who, names, start);
		return;
	}
	state = menu_pad_tap_by_reads(pad, buttons, count, &reads);
	if (state == MENU_PAD_PENDING)
	{
		menu_pad_press_each(pad->port, buttons, count);
		fprintf(stderr, "port online: pad: %s%s: no read of the gamepad in %g s; pressed for 0.1 s each at %.2f s\n",
			who, names, MENU_PAD_TAP_WAIT, menu_pad_now());
	}
	else if (state != MENU_PAD_IDLE)
	{
		menu_pad_set(pad->port, NULL, 0);
		fprintf(stderr, "port online: pad: %s%s: the game stopped reading the gamepad; up at %.2f s\n",
			who, names, menu_pad_now());
	}
	else
	{
		for (i = 0; i < count; i++)
			down += menu_pad_reads_of(buttons[i]);
		fprintf(stderr, "port online: pad: %s%s tapped at %.2f s (%d read%s down, %lu reads in %.2f s)\n",
			who, names, start, down, down == 1 ? "" : "s", reads, menu_pad_now() - start);
	}
}

#define MENU_PAD_BLANKS " \t"

/* a line's next word, or NULL */
static const char *menu_pad_word(char **words)
{
	return strtok_r(0, MENU_PAD_BLANKS, words);
}

/* a button by its name, or NULL */
static const struct menu_pad_button *menu_pad_button_named(const char *name)
{
	size_t i;
	for (i = 0; i < sizeof(menu_pad_buttons) / sizeof(menu_pad_buttons[0]); i++)
		if (strcmp(name, menu_pad_buttons[i].name) == 0)
			return &menu_pad_buttons[i];
	return 0;
}

/* a stick's position from a word: -1 to 1 scaled to -32767 to 32767, or 0 with *bad set */
static short menu_pad_axis(const char *word, int *bad)
{
	char *end = 0;
	double value = word ? strtod(word, &end) : 0;
	if (!word || end == word || *end || !(value >= -1.0 && value <= 1.0))
	{
		*bad = 1;
		return 0;
	}
	return (short)(value * 32767.0);
}

/* reads the rest of a steer line and, when steering is on, saves the
   gamepad state for the game's next read. The newest line wins.
   Returns 0 for a bad line and 1 for a valid one even when steering is off */
static int menu_pad_steer_line(struct menu_pad *pad, char **words)
{
	struct menu_pad_steer_state state;
	const char *word = menu_pad_word(words);
	char *end = 0;
	long reads = word ? strtol(word, &end, 10) : 0;
	int bad = 0;
	memset(&state, 0, sizeof(state));
	if (!word || end == word || *end || reads < 1 || reads > MENU_PAD_STEER_MAX_READS)
		return 0;
	while ((word = menu_pad_word(words)) != 0)
	{
		int stick = strcmp(word, "left") == 0 ? 0 : strcmp(word, "right") == 0 ? 2 : -1;
		if (stick >= 0)
		{
			state.sticks[stick] = menu_pad_axis(menu_pad_word(words), &bad);
			state.sticks[stick + 1] = menu_pad_axis(menu_pad_word(words), &bad);
		}
		else
		{
			const struct menu_pad_button *button = menu_pad_button_named(word);
			if (!button)
				bad = 1;
			else if (button->analog >= 0)
				state.analog[button->analog] = 255;
			else
				state.bits |= button->bits;
		}
		if (bad)
			return 0;
	}
	if (!menu_pad_taps_counted())
	{
		static int said;
		if (!said++)
			fprintf(stderr, "port online: pad: steer lines need HALO2_PORT_GAMEPADS=0: left out\n");
		return 1;
	}
	menu_pad_count_reads();
	pthread_mutex_lock(&menu_pad_lock);
	pad->steer = state;
	pad->steer_left = (int)reads;
	pad->steer_new = 1;
	pthread_mutex_unlock(&menu_pad_lock);
	if (!pad->steers || menu_pad_now() - pad->steer_last > MENU_PAD_STEER_REST)
		fprintf(stderr, "port online: pad: %ssteer lines from %.2f s (%lu before)\n", menu_pad_who(pad),
			menu_pad_now(), pad->steers);
	menu_pad_steer_last = pad->steer_last = menu_pad_now();
	pad->steers++;
	return 1;
}

/* Plug in any missing gamepads from index 0 through last, in order.
   This makes gamepad N the game's controller N if nothing else holds
   a port. Return 1 if all are plugged in or 0 if no port is free. */
static int menu_pad_plug(int last)
{
	int i;
	for (i = 0; i <= last; i++)
	{
		if (menu_pads[i].port >= 0)
			continue;
		if (menu_pad_taps_counted())
			menu_pad_count_reads();
		int port = port_gamepad_claim();
		if (port < 0)
		{
			fprintf(stderr, "port online: pad: %sno port is free for the gamepad at %.2f s\n", menu_pad_who(&menu_pads[i]), menu_pad_now());
			return 0;
		}
		pthread_mutex_lock(&menu_pad_lock);
		menu_pads[i].port = port;
		pthread_mutex_unlock(&menu_pad_lock);
		fprintf(stderr, "port online: pad: %splugged into port %d at %.2f s\n", menu_pad_who(&menu_pads[i]), port, menu_pad_now());
	}
	return 1;
}

/* One function for each command but "steer", given the words after the
   command. It carries the command out before it returns, and returns a
   nonzero value. For a bad line it does nothing and returns 0. */

static int menu_pad_end_line(char **words)
{
	if (menu_pad_word(words))
		return 0;
	/* the runtime's own way to end a run (host_faults.h): its line,
	   then the end Ctrl+C gives on this host */
	fprintf(stderr, "port online: pad: asked to end the run at %.2f s\n", menu_pad_now());
	fflush(stderr);
	port_host_interrupt();
	return 1;
}

static int menu_pad_tap_line(struct menu_pad *pad, char **words)
{
	const struct menu_pad_button *buttons[MENU_PAD_TAP_MOST];
	const char *name;
	int count = 0;
	while ((name = menu_pad_word(words)) != NULL)
	{
		if (count == MENU_PAD_TAP_MOST || !(buttons[count] = menu_pad_button_named(name)))
			return 0;
		count++;
	}
	if (count)
		menu_pad_tap(pad, buttons, count);
	return count;
}

static int menu_pad_press_line(struct menu_pad *pad, char **words)
{
	const char *name = menu_pad_word(words), *seconds = menu_pad_word(words);
	const struct menu_pad_button *button = name ? menu_pad_button_named(name) : NULL;
	char *end = NULL;
	double hold = seconds ? strtod(seconds, &end) : 0;
	if (!button || hold <= 0 || *end || menu_pad_word(words))
		return 0;
	menu_pad_set(pad->port, button, 1);
	fprintf(stderr, "port online: pad: %s%s down at %.2f s\n", menu_pad_who(pad), button->name, menu_pad_now());
	menu_pad_sleep(hold);
	menu_pad_set(pad->port, button, 0);
	fprintf(stderr, "port online: pad: %s%s up at %.2f s\n", menu_pad_who(pad), button->name, menu_pad_now());
	return 1;
}

/* Split one line in place and handle its command. Any command but "end"
   can begin with "pad N". Return 0 if the caller should report a bad line.
   A nonzero result also covers a command skipped because menu_pad_plug
   already reported that no port was free. */
static int menu_pad_whole_line(char *line)
{
	struct menu_pad *pad = menu_pads;
	char *words = NULL;
	const char *word = strtok_r(line, MENU_PAD_BLANKS, &words);
	if (word && strcmp(word, "pad") == 0)
	{
		word = menu_pad_word(&words);
		if (!word || word[0] < '1' || word[0] > '0' + MENU_PADS || word[1])
			return 0;
		pad = &menu_pads[word[0] - '1'];
		if (!menu_pad_plug(word[0] - '1'))
			return 1;               /* menu_pad_plug has told of it */
		word = menu_pad_word(&words);
		if (word && strcmp(word, "plug") == 0)
			return !menu_pad_word(&words);
		if (word && strcmp(word, "end") == 0)
			return 0;
	}
	if (!word)
		return 0;
	if (strcmp(word, "steer") == 0)
		return menu_pad_steer_line(pad, &words);
	menu_pad_steer_end(pad);
	if (strcmp(word, "end") == 0)
		return menu_pad_end_line(&words);
	if (strcmp(word, "tap") == 0)
		return menu_pad_tap_line(pad, &words);
	return strcmp(word, "press") == 0 && menu_pad_press_line(pad, &words);
}

/* Carry out one line as it was read from the file, its end included, and
   report on standard error a line that is left out. The line is cut into
   words in place. */
static void menu_pad_line(char *line)
{
	char whole[MENU_PAD_LINE];
	line[strcspn(line, "\r\n")] = 0;
	snprintf(whole, sizeof(whole), "%s", line);
	if (!menu_pad_whole_line(line))
		fprintf(stderr, "port online: pad: line left out: %s\n", whole);
}

/* reads the file's new lines, again and again, and makes each press before the next */
static void *menu_pad_thread(void *unused)
{
	long offset = 0;
	char line[MENU_PAD_LINE];
	int longer = 0;             /* in the middle of a line that is too long */
	(void)unused;
	/* The first call of a thread of its own: on Linux it asks for a signal
	   stack to report a stack overflow as on the game's threads. The call
	   can fail or be disabled. On Windows the runtime's thread start asks
	   for room for the report */
	port_host_fault_stack();
	if (!menu_pad_plug(0))
		return 0;
	for (;;)
	{
		FILE *f;
		if (menu_pad_taps_counted())
			menu_pad_count_reads();
		f = fopen(menu_pad_file, "rb");
		if (f)
		{
			if (fseek(f, offset, SEEK_SET) == 0)
			{
				/* a whole line only: one still being written is read next
				   time; one longer than any press is passed over to its end */
				while (fgets(line, sizeof(line), f))
				{
					int whole = strchr(line, '\n') != 0;
					if (!whole && strlen(line) < sizeof(line) - 1)
						break;
					offset += (long)strlen(line);
					if (whole && !longer)
						menu_pad_line(line);
					else if (whole)
						fprintf(stderr, "port online: pad: line left out: longer than %d characters\n", MENU_PAD_LINE - 2);
					longer = !whole;
				}
			}
			fclose(f);
		}
		menu_pad_sleep(menu_pad_now() - menu_pad_steer_last < MENU_PAD_STEER_REST ? MENU_PAD_STEER_POLL_SECONDS :
			MENU_PAD_POLL_SECONDS);
	}
	return 0;
}

/* Start the command thread if PORT_ONLINE_MENU_PAD names a file.
   This runs before main with the other static constructors. */
__attribute__((constructor)) static void menu_pad_begin(void)
{
	pthread_t thread;
	const char *file = port_setting("PORT_ONLINE_MENU_PAD");
	if (!file)
		return;
	clock_gettime(CLOCK_MONOTONIC, &menu_pad_start);
	snprintf(menu_pad_file, sizeof(menu_pad_file), "%s", file);
	if (pthread_create(&thread, 0, menu_pad_thread, 0) != 0)
		fprintf(stderr, "port online: pad: no thread\n");
	else
		pthread_detach(thread);
}
