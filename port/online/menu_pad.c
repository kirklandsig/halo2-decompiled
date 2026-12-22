/* port/online/menu_pad.c: a gamepad that a script outside the program
   presses while the program runs, for menu_run.py's runs of the whole game
   through its menus (round 245). The runtime's scripted gamepad
   (port/runtime/gamepad_script.c) reads its whole script at the start, so
   its presses come at fixed times; a copy that the host's load slows down
   then gets a press before its screen is there. Here the presses come when
   the script outside decides, from what the copy shows.

   With PORT_ONLINE_MENU_PAD naming a file, a thread plugs one gamepad into
   the runtime's first free port at the start and reads the lines added to
   the file from then on (the file may not exist yet; it is read again
   every 50 ms), each one press:

       press BUTTON HOLD      down at once, up HOLD seconds later
       tap BUTTON             down for one of the game's reads of the
                              gamepad (two for an analog button), then up
                              for one more before the next line
       tap BUTTON BUTTON ...  (up to four, round 248) each down in turn
                              for its reads, the next one going down at
                              the very read the one before it is let go;
                              then up for one more read
       steer READS [BUTTON ...] [left X Y] [right X Y]
                              (round 268) the whole gamepad at once, for a
                              player in a map: the buttons named are down
                              and the sticks stand at X and Y (-1 to 1, up
                              and right positive) from the game's next read
                              for READS of its reads, then everything is
                              let go. The line does not wait: the next
                              steer line takes its place at once, so a
                              script that steers a player from what the
                              copy's memory shows can write one a frame,
                              and a player whose script stops writing
                              stands still
       end                    (round 263) the program ends itself, the way
                              the host's Ctrl+C ends it (the runtime's
                              port_host_interrupt): for a copy that the
                              script outside must not signal (a Windows
                              program under Wine)

   A tap is for a list. The game's menus take a held dpad direction again
   once it has been down 250 ms (function_1907bf), so on a slow copy a
   hold of 0.8 s moved two or three items, and a list that wraps round
   then ends on an item that looks like a lost move. A tap of two
   buttons is for a move and a choice together: the system link browser
   takes its focus back to the first item whenever its list of games
   changes, which at slow frames often came in the three reads between a
   dpad tap and the A tap of the next line (round 248). A tap counts the
   game's reads through the runtime's before-read call (the hook a
   backend uses that reads its devices when asked), so it is taken only
   with HALO2_PORT_GAMEPADS=0, where no device backend needs that call;
   otherwise, or when the game does not read the gamepad for 30 s, a tap
   is a 0.1 s press. With HALO2_PORT_GAMEPADS=0 the reads are counted
   from the start (menu_pad_reads; menu_run.py reads it for the copy's
   frame times, round 248).

   BUTTON is one of the game's own button names (its text parser's list,
   the order the runtime's input follows): a-button, b-button, x-button,
   y-button, black-button, white-button, left-trigger, right-trigger
   (analog, pressed fully), dpad-up, dpad-down, dpad-left, dpad-right,
   start-button, back-button, left-thumb, right-thumb (digital). Presses
   are made one after another, in the file's order; a press or a tap ends
   a steer line that is still held. A steer line needs the count of the
   game's reads, as a tap does (HALO2_PORT_GAMEPADS=0); without it the
   line is reported once and left out. Each press and
   release is written to the standard error as "port online: pad: ..."
   with its time from the start. A line that does not read whole is
   reported and left out. Without the variable it does nothing.

   Host code, through the runtime's backend calls
   (port/runtime/host_input.h), as a host input device would press them.
   The thread is one this file starts itself, so its first call is the
   runtime's port_host_fault_stack (port/runtime/host_faults.h): on Linux
   that gives it an alternate signal stack, so a stack overflow on it is
   reported as on the game's threads; on Windows the host layer's thread
   start keeps the room already (round 263). */

#ifndef _WIN32
#define _GNU_SOURCE
#endif
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "../runtime/host_faults.h"
#include "../runtime/host_input.h"

#define MENU_PAD_POLL_SECONDS 0.05
#define MENU_PAD_STEER_POLL_SECONDS 0.01 /* while steer lines come: a line is read before the next frame */
#define MENU_PAD_STEER_REST 2.0          /* so long after the last of them */
#define MENU_PAD_LINE 256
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
	while (nanosleep(&t, &t) != 0)
		;
}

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

/* a tap's state, moved on by the game's thread in menu_pad_before_read */
enum
{
	MENU_PAD_IDLE,
	MENU_PAD_PENDING, /* asked for: down at the game's next read */
	MENU_PAD_DOWN,    /* down; menu_pad_left more reads see it down */
	MENU_PAD_UP       /* up; menu_pad_left more reads see it up */
};
static volatile int menu_pad_port = -1;
static volatile int menu_pad_state = MENU_PAD_IDLE;
static volatile int menu_pad_left;
#define MENU_PAD_TAP_MOST 4
static volatile int menu_pad_tap_reads; /* reads the button down now is down for */
static const struct menu_pad_button *volatile menu_pad_tap_button; /* the button down now */
static const struct menu_pad_button *menu_pad_tap_buttons[MENU_PAD_TAP_MOST]; /* a tap's buttons, in turn */
static volatile int menu_pad_tap_count; /* how many */
static volatile int menu_pad_tap_next;  /* the next one to go down */
static volatile unsigned long menu_pad_reads; /* the game's reads of the port */
static int menu_pad_taps;                     /* 1: taps count reads; -1: they cannot */

/* a steer line's state (round 268): written by this file's thread, taken
   up by the game's at its next read, both under the lock */
struct menu_pad_steer_state
{
	unsigned char analog[8];
	unsigned short bits;
	short sticks[4]; /* left x and y, right x and y */
};
static pthread_mutex_t menu_pad_steer_lock = PTHREAD_MUTEX_INITIALIZER;
static struct menu_pad_steer_state menu_pad_steer;
static int menu_pad_steer_new;            /* a line not taken up yet */
static int menu_pad_steer_left;           /* reads it is held for still */
static double menu_pad_steer_last = -1e9; /* when the last line was read */
static unsigned long menu_pad_steers;     /* how many were */

/* the game's thread, before a read: the newest steer line set, or let go
   once it has been held for its reads */
static void menu_pad_steer_read(int port)
{
	static const unsigned char none[8];
	pthread_mutex_lock(&menu_pad_steer_lock);
	if (menu_pad_steer_left > 0)
	{
		if (menu_pad_steer_new)
			port_gamepad_set_state(port, menu_pad_steer.bits, menu_pad_steer.analog, menu_pad_steer.sticks[0],
				menu_pad_steer.sticks[1], menu_pad_steer.sticks[2], menu_pad_steer.sticks[3]);
		menu_pad_steer_new = 0;
		if (--menu_pad_steer_left == 0)
			menu_pad_steer_left = -1; /* let go at the read after this one */
	}
	else if (menu_pad_steer_left < 0)
	{
		menu_pad_steer_left = 0;
		port_gamepad_set_state(port, 0, none, 0, 0, 0, 0);
	}
	pthread_mutex_unlock(&menu_pad_steer_lock);
}

/* a steer line still held is let go: a press or a tap comes next */
static void menu_pad_steer_end(int port)
{
	static const unsigned char none[8];
	pthread_mutex_lock(&menu_pad_steer_lock);
	if (menu_pad_steer_left != 0)
		port_gamepad_set_state(port, 0, none, 0, 0, 0, 0);
	menu_pad_steer_left = menu_pad_steer_new = 0;
	pthread_mutex_unlock(&menu_pad_steer_lock);
}

/* runs in the game's thread just before XInputGetState copies a port's
   state, so the state set here is the one that read sees */
static void PORT_HOST_CALL menu_pad_before_read(int port)
{
	if (port != menu_pad_port)
		return;
	menu_pad_reads++;
	menu_pad_steer_read(port);
	switch (menu_pad_state)
	{
	case MENU_PAD_PENDING:
		menu_pad_set(port, menu_pad_tap_button, 1);
		menu_pad_left = menu_pad_tap_reads - 1;
		__sync_synchronize();
		menu_pad_state = MENU_PAD_DOWN;
		break;
	case MENU_PAD_DOWN:
		if (menu_pad_left > 0)
		{
			menu_pad_left--;
			break;
		}
		if (menu_pad_tap_next < menu_pad_tap_count)
		{
			/* the tap's next button, down at this read as the one before goes up */
			menu_pad_tap_button = menu_pad_tap_buttons[menu_pad_tap_next++];
			menu_pad_tap_reads = menu_pad_tap_button->analog >= 0 ? 2 : 1;
			menu_pad_set(port, menu_pad_tap_button, 1);
			menu_pad_left = menu_pad_tap_reads - 1;
			break;
		}
		menu_pad_set(port, menu_pad_tap_button, 0);
		menu_pad_left = 1;
		__sync_synchronize();
		menu_pad_state = MENU_PAD_UP;
		break;
	case MENU_PAD_UP:
		if (--menu_pad_left <= 0)
			menu_pad_state = MENU_PAD_IDLE;
		break;
	}
}

/* whether taps can count the game's reads (see the top of the file) */
static int menu_pad_taps_counted(void)
{
	const char *enabled = getenv("HALO2_PORT_GAMEPADS");
	if (menu_pad_taps == 0)
	{
		menu_pad_taps = enabled && enabled[0] == '0' ? 1 : -1;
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

/* a tap of one button or several in turn (see the top of the file), made
   before it returns */
static void menu_pad_tap(int port, const struct menu_pad_button *const *buttons, int count)
{
	double start = menu_pad_now();
	unsigned long reads = menu_pad_reads;
	char names[MENU_PAD_LINE];
	int i, down = 0;
	menu_pad_tap_names(names, sizeof(names), buttons, count);
	if (!menu_pad_taps_counted())
	{
		for (i = 0; i < count; i++)
		{
			menu_pad_set(port, buttons[i], 1);
			menu_pad_sleep(0.1);
		}
		menu_pad_set(port, buttons[count - 1], 0);
		fprintf(stderr, "port online: pad: %s pressed for 0.1 s each at %.2f s\n", names, start);
		return;
	}
	/* again before every tap: the runtime's start of its device backends
	   (XInitDevices) sets the calls after this thread has begun */
	port_gamepad_backend_calls(menu_pad_before_read, 0);
	for (i = 0; i < count; i++)
	{
		menu_pad_tap_buttons[i] = buttons[i];
		down += buttons[i]->analog >= 0 ? 2 : 1;
	}
	menu_pad_tap_count = count;
	menu_pad_tap_next = 1;
	menu_pad_tap_button = buttons[0];
	menu_pad_tap_reads = buttons[0]->analog >= 0 ? 2 : 1;
	__sync_synchronize();
	menu_pad_state = MENU_PAD_PENDING;
	while (menu_pad_state != MENU_PAD_IDLE && menu_pad_now() - start < MENU_PAD_TAP_WAIT)
		menu_pad_sleep(0.005);
	if (__sync_bool_compare_and_swap(&menu_pad_state, MENU_PAD_PENDING, MENU_PAD_IDLE))
	{
		for (i = 0; i < count; i++)
		{
			menu_pad_set(port, buttons[i], 1);
			menu_pad_sleep(0.1);
		}
		menu_pad_set(port, buttons[count - 1], 0);
		fprintf(stderr, "port online: pad: %s: no read of the gamepad in %g s; pressed for 0.1 s each at %.2f s\n",
			names, MENU_PAD_TAP_WAIT, menu_pad_now());
		return;
	}
	if (menu_pad_state != MENU_PAD_IDLE)
	{
		menu_pad_state = MENU_PAD_IDLE;
		menu_pad_set(port, menu_pad_tap_button, 0);
		fprintf(stderr, "port online: pad: %s: the game stopped reading the gamepad; up at %.2f s\n",
			names, menu_pad_now());
		return;
	}
	fprintf(stderr, "port online: pad: %s tapped at %.2f s (%d read%s down, %lu reads in %.2f s)\n",
		names, start, down, down == 1 ? "" : "s", menu_pad_reads - reads, menu_pad_now() - start);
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

/* a stick's position from a word: -1 to 1, or 0 with *bad set */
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

/* "steer READS [BUTTON ...] [left X Y] [right X Y]", its first word read:
   the state is set at the game's next read; 0 when the line does not read
   whole */
static int menu_pad_steer_line(int port, char **save)
{
	struct menu_pad_steer_state state;
	char *word = strtok_r(0, " \t", save), *end = 0;
	long reads = word ? strtol(word, &end, 10) : 0;
	int bad = 0;
	memset(&state, 0, sizeof(state));
	if (!word || end == word || *end || reads < 1 || reads > 1000)
		return 0;
	while ((word = strtok_r(0, " \t", save)) != 0)
	{
		int stick = strcmp(word, "left") == 0 ? 0 : strcmp(word, "right") == 0 ? 2 : -1;
		if (stick >= 0)
		{
			state.sticks[stick] = menu_pad_axis(strtok_r(0, " \t", save), &bad);
			state.sticks[stick + 1] = menu_pad_axis(strtok_r(0, " \t", save), &bad);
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
	port_gamepad_backend_calls(menu_pad_before_read, 0); /* again, as before a tap */
	pthread_mutex_lock(&menu_pad_steer_lock);
	menu_pad_steer = state;
	menu_pad_steer_left = (int)reads;
	menu_pad_steer_new = 1;
	pthread_mutex_unlock(&menu_pad_steer_lock);
	(void)port;
	if (menu_pad_now() - menu_pad_steer_last > MENU_PAD_STEER_REST)
		fprintf(stderr, "port online: pad: steer lines from %.2f s (%lu before)\n", menu_pad_now(), menu_pad_steers);
	menu_pad_steer_last = menu_pad_now();
	menu_pad_steers++;
	return 1;
}

/* one line of the file: a press, made before it returns */
static void menu_pad_line(int port, char *line)
{
	char *word, *name, *end, *save = 0;
	char whole[MENU_PAD_LINE];
	double hold = 0;
	const struct menu_pad_button *buttons[MENU_PAD_TAP_MOST];
	int count = 0;
	char *cut = strchr(line, '\n');
	if (cut)
		*cut = 0;
	cut = strchr(line, '\r');
	if (cut)
		*cut = 0;
	snprintf(whole, sizeof(whole), "%s", line);
	/* "press BUTTON HOLD", "tap BUTTON [BUTTON ...]", "steer READS ..." or "end", the words apart by spaces */
	word = strtok_r(line, " \t", &save);
	if (word && strcmp(word, "steer") == 0)
	{
		if (!menu_pad_steer_line(port, &save))
			fprintf(stderr, "port online: pad: line left out: %s\n", whole);
		return;
	}
	menu_pad_steer_end(port);
	if (word && strcmp(word, "end") == 0)
	{
		if (strtok_r(0, " \t", &save))
		{
			fprintf(stderr, "port online: pad: line left out: %s\n", whole);
			return;
		}
		/* the runtime's own way to end a run (host_faults.h): its line,
		   then the end Ctrl+C gives on this host */
		fprintf(stderr, "port online: pad: asked to end the run at %.2f s\n", menu_pad_now());
		fflush(stderr);
		port_host_interrupt();
		return;
	}
	if (word && strcmp(word, "tap") == 0)
	{
		while ((name = strtok_r(0, " \t", &save)) != 0)
		{
			if (count == MENU_PAD_TAP_MOST || !(buttons[count] = menu_pad_button_named(name)))
			{
				count = 0;
				break;
			}
			count++;
		}
		if (!count)
		{
			fprintf(stderr, "port online: pad: line left out: %s\n", whole);
			return;
		}
		menu_pad_tap(port, buttons, count);
		return;
	}
	name = word ? strtok_r(0, " \t", &save) : 0;
	end = name ? strtok_r(0, " \t", &save) : 0;
	if (end)
		hold = strtod(end, &end);
	if (!word || !name || strcmp(word, "press") != 0 || hold <= 0 || !end || *end
		|| strtok_r(0, " \t", &save) || !(buttons[0] = menu_pad_button_named(name)))
	{
		fprintf(stderr, "port online: pad: line left out: %s\n", whole);
		return;
	}
	menu_pad_set(port, buttons[0], 1);
	fprintf(stderr, "port online: pad: %s down at %.2f s\n", buttons[0]->name, menu_pad_now());
	menu_pad_sleep(hold);
	menu_pad_set(port, buttons[0], 0);
	fprintf(stderr, "port online: pad: %s up at %.2f s\n", buttons[0]->name, menu_pad_now());
}

static void *menu_pad_thread(void *unused)
{
	long offset = 0;
	char line[MENU_PAD_LINE];
	int port, longer = 0;
	(void)unused;
	port_host_fault_stack(); /* first of all: a stack overflow here is reported too */
	port = port_gamepad_claim();
	menu_pad_port = port;
	fprintf(stderr, "port online: pad: plugged into port %d at %.2f s\n", port, menu_pad_now());
	if (port < 0)
		return 0;
	for (;;)
	{
		FILE *f;
		/* the reads are counted from the start (round 248: menu_run.py
		   reads menu_pad_reads, one a frame, for the copy's frame times);
		   set again each time, as the runtime's start of its device
		   backends may set the calls after this thread has begun */
		if (menu_pad_taps_counted())
			port_gamepad_backend_calls(menu_pad_before_read, 0);
		f = fopen(menu_pad_file, "r");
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
						menu_pad_line(port, line);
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

/* runs before main, with the other files' static constructors */
__attribute__((constructor)) static void menu_pad_begin(void)
{
	pthread_t thread;
	const char *file = getenv("PORT_ONLINE_MENU_PAD");
	if (!file || !*file)
		return;
	clock_gettime(CLOCK_MONOTONIC, &menu_pad_start);
	snprintf(menu_pad_file, sizeof(menu_pad_file), "%s", file);
	if (pthread_create(&thread, 0, menu_pad_thread, 0) != 0)
		fprintf(stderr, "port online: pad: no thread\n");
	else
		pthread_detach(thread);
}
