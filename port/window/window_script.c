/* port/window/window_script.c: the keyboard and the mouse played by a script.
   HALO2_PORT_WINDOW_KEY_SCRIPT names a text file of timed steps
   (docs/scripts_and_counts.md, "A scripted keyboard and mouse"). They look like those
   of the runtime's gamepad script (port/runtime/docs/gamepad_script.md), with the
   names of a map's keys and mouse buttons in place of the gamepad's.

   It is for a run with nobody at the keyboard whose input must still come the
   keyboard's way: through the map, the taps, the mouse's speed and the window's
   port, which is the gamepad port that the keyboard and mouse fill. So the
   steps are made through the calls that a real key takes
   (window_parts.h), on the presenting thread, each time the window has taken its
   own events. One step a line, # begins a remark:

       TIME press NAME [HOLD]   down at TIME, up HOLD later (0.5 s without one)
       TIME down NAME           held from TIME
       TIME up NAME
       TIME tap NAME            down and up at once, as for a real tap
       TIME mouse X Y           the mouse moving at X, Y pixels a second
                                (right and down positive) until told again
       TIME wheel up|down       a notch of the wheel
       TIME release             every key and button up, the mouse still
       TIME close               request a close, as from the title bar

   TIME is seconds after the window opened (30, 12.5), or after the step before
   when it starts with a +. With an r after a whole number it counts the game's
   reads of the window's port: 600r comes due after the 600th read,
   and +3r three reads after the step before.
   HOLD gives the delay before the script releases the key or button.
   It uses seconds or reads. For example, press space 4r sends the release
   four reads after the press. The game can keep the button down longer
   while it waits for an update.

   The steps are made in the file's order, each when its time has come and the
   one before it is made. A press waits if 32 presses still await release.
   A tap waits for at least two before-read callbacks after the previous tap.
   Checks for the first player's seat count too.
   In a level the game can see a tap held longer.

   Start at port_window_script_read to see how the window loads the file.
   port_window_script_run plays the steps that are due. In follow mode
   it also calls port_window_script_more to read new lines. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "window_parts.h"

#define PORT_WINDOW_SCRIPT_STEPS 2048
#define PORT_WINDOW_SCRIPT_HELD 32
#define PORT_WINDOW_SCRIPT_WORDS 6
/* a followed file is looked at again after this long (seconds) */
#define PORT_WINDOW_SCRIPT_LOOK 0.05
#define PORT_WINDOW_SCRIPT_HOLD 0.5           /* a press without a hold of its own (seconds) */
#define PORT_WINDOW_SCRIPT_READS 4294967295.0 /* the most reads a time can count to */

enum
{
	PORT_WINDOW_STEP_PRESS, PORT_WINDOW_STEP_DOWN, PORT_WINDOW_STEP_UP, PORT_WINDOW_STEP_TAP,
	PORT_WINDOW_STEP_MOUSE, PORT_WINDOW_STEP_WHEEL, PORT_WINDOW_STEP_RELEASE, PORT_WINDOW_STEP_CLOSE,
	PORT_WINDOW_STEPS
};
static const char *const port_window_step_words[PORT_WINDOW_STEPS] = {
	"press", "down", "up", "tap", "mouse", "wheel", "release", "close"};

/* a time or a length of time: seconds, or the game's reads */
struct port_window_when
{
	double value;
	int in_reads;
};

struct port_window_step
{
	int action, line;
	int relative; /* the time counts from the step before */
	struct port_window_when at, hold;
	struct port_window_input input; /* the key or mouse button; for the wheel, code is 1 up, 2 down */
	char name[16];                  /* and its name, for the log */
	double x, y;                    /* the mouse's speed */
};

/* now: seconds since the window opened, and the game's reads of its port by then */
struct port_window_moment
{
	double seconds;
	unsigned long reads;
};

static struct
{
	struct port_window_step *steps;
	int count, next, running;
	/* HALO2_PORT_WINDOW_KEY_SCRIPT_FOLLOW=1: the file stays open and is read on
	   while somebody writes it. The lines so far, and when it was looked at */
	FILE *file;
	int lines;
	double looked_at;
	/* the last step's moment, and the last tap's reads */
	struct port_window_moment made_at;
	int tapped;
	unsigned long tap_reads;
	/* The presses still to be released. Each is a copy of its step, with the
	   time of the release in at. */
	struct port_window_step held[PORT_WINDOW_SCRIPT_HELD];
	int held_count;
	/* the mouse's speed, and when its motion was last given */
	double speed_x, speed_y, moved_at;
} port_window_script;

/* told to any thread that asks for the window's status */
static struct port_window_script_counts port_window_script_counted;

void port_window_script_counts(struct port_window_script_counts *counts)
{
	counts->steps = __atomic_load_n(&port_window_script_counted.steps, __ATOMIC_RELAXED);
	counts->made = __atomic_load_n(&port_window_script_counted.made, __ATOMIC_RELAXED);
	counts->refused = __atomic_load_n(&port_window_script_counted.refused, __ATOMIC_RELAXED);
}

/* ---- the file ---- */

/* Parse a time into *when. Return 1 if the whole word gives seconds
   (12.5) or a whole number of gamepad reads (600r), otherwise 0. */
static int port_window_script_when(const char *word, struct port_window_when *when)
{
	char *end;
	if (word[0] != '.' && (word[0] < '0' || word[0] > '9'))
		return 0;
	when->value = strtod(word, &end);
	when->in_reads = strcmp(end, "r") == 0;
	if (when->in_reads)
		return when->value <= PORT_WINDOW_SCRIPT_READS && when->value == (double)(unsigned long)when->value;
	return *end == 0;
}

/* Parse a mouse speed in pixels per second into *speed. Return 1 if
   the whole word is a number from -1e9 through 1e9, otherwise 0.
   The range check also rejects nan and inf, which strtod accepts. */
static int port_window_script_speed(const char *word, double *speed)
{
	char *end;
	*speed = strtod(word, &end);
	return end != word && *end == 0 && *speed >= -1e9 && *speed <= 1e9;
}

/* Cut the line into words, up to a remark. Return the number of words,
   at most PORT_WINDOW_SCRIPT_WORDS. */
static int port_window_script_words(char *line, char *words[PORT_WINDOW_SCRIPT_WORDS])
{
	int count = 0;
	line[strcspn(line, "#\r\n")] = 0;
	while (count < PORT_WINDOW_SCRIPT_WORDS)
	{
		while (*line == ' ' || *line == '\t')
			line++;
		if (!*line)
			break;
		words[count++] = line;
		line += strcspn(line, " \t");
		if (*line)
			*line++ = 0;
	}
	return count;
}

/* Parse the words after the action into step. Return NULL, or a message
   that says what is wrong with them. */
static const char *port_window_script_rest(struct port_window_step *step, char *const *words, int count)
{
	if (step->action == PORT_WINDOW_STEP_RELEASE || step->action == PORT_WINDOW_STEP_CLOSE)
		return count ? "release and close take no more words" : NULL;
	if (step->action == PORT_WINDOW_STEP_WHEEL)
	{
		if (count != 1 || (strcmp(words[0], "up") != 0 && strcmp(words[0], "down") != 0))
			return "wheel takes up or down";
		step->input.code = words[0][0] == 'u' ? PORT_WINDOW_WHEEL_UP : PORT_WINDOW_WHEEL_DOWN;
		return NULL;
	}
	if (step->action == PORT_WINDOW_STEP_MOUSE)
		return count == 2 && port_window_script_speed(words[0], &step->x) && port_window_script_speed(words[1], &step->y) ?
			NULL : "mouse takes two speeds in pixels a second, right and down";
	if (!count || !port_window_input_named(words[0], strlen(words[0]), &step->input) ||
		(step->input.kind != PORT_WINDOW_KEY && step->input.kind != PORT_WINDOW_BUTTON))
		return "the action needs the name of a key or of a mouse button, as the map names them";
	snprintf(step->name, sizeof(step->name), "%s", words[0]);
	if (step->action == PORT_WINDOW_STEP_PRESS && count == 2)
		return port_window_script_when(words[1], &step->hold) && step->hold.value > 0 ? NULL :
			"the hold is not seconds (3) or reads (4r), more than none";
	return count == 1 ? NULL : "too many words";
}

/* Parse one script line into step. The caller must set step->action to
   zero and step->hold to the default duration before the call.
   Return 1 for a step, 0 for a blank line or a comment, and -1 for an
   invalid line. Set *why to the error message on failure or NULL otherwise. */
static int port_window_script_line(char *line, struct port_window_step *step, const char **why)
{
	char *words[PORT_WINDOW_SCRIPT_WORDS];
	const int count = port_window_script_words(line, words);
	*why = NULL;
	if (!count)
		return 0;
	step->relative = words[0][0] == '+';
	if (count < 2)
		*why = "the line needs a time and an action";
	else if (!port_window_script_when(words[0] + step->relative, &step->at))
		*why = "the time is not seconds (12.5), reads (600r) or one of them after a +";
	else
	{
		while (step->action < PORT_WINDOW_STEPS && strcmp(words[1], port_window_step_words[step->action]) != 0)
			step->action++;
		*why = step->action == PORT_WINDOW_STEPS ? "the action is not press, down, up, tap, mouse, wheel, release or close" :
			port_window_script_rest(step, words + 2, count - 2);
	}
	return *why ? -1 : 1;
}

/* Read the next line and return 1, or return 0 if no line is available.
   Discard any text that does not fit in the buffer, even outside a remark.
   Set *whole to 1 if the line ends with a newline, even if that newline
   falls outside the buffer. Set it to 0 if the file ends first. */
static int port_window_script_next_line(char *line, int size, int *whole)
{
	int c = '\n';
	if (!fgets(line, size, port_window_script.file))
		return 0;
	if (!strchr(line, '\n'))
		do
			c = fgetc(port_window_script.file);
		while (c != '\n' && c != EOF);
	*whole = c == '\n';
	return 1;
}

/* Read script steps from the current file position. In follow mode,
   rewind to the start of an unfinished last line so the next call
   can read it again when its newline arrives. */
static void port_window_script_lines(int follow)
{
	static char line[512];
	for (;;)
	{
		struct port_window_step step = {.hold = {PORT_WINDOW_SCRIPT_HOLD, 0}};
		const char *why;
		const long at = ftell(port_window_script.file);
		int parsed, whole;
		if (!port_window_script_next_line(line, sizeof(line), &whole))
			break;
		if (follow && !whole)
		{
			fseek(port_window_script.file, at, SEEK_SET);
			break;
		}
		step.line = ++port_window_script.lines;
		parsed = port_window_script_line(line, &step, &why);
		if (parsed > 0 && port_window_script.count == PORT_WINDOW_SCRIPT_STEPS)
		{
			parsed = -1;
			why = "the script holds no more steps";
		}
		if (parsed > 0)
		{
			port_window_script.steps[port_window_script.count++] = step;
			__atomic_add_fetch(&port_window_script_counted.steps, 1, __ATOMIC_RELAXED);
		}
		else if (parsed < 0)
		{
			__atomic_add_fetch(&port_window_script_counted.refused, 1, __ATOMIC_RELAXED);
			fprintf(stderr, "port window: key script: line %d left out: %s\n", step.line, why);
		}
	}
	/* Seek to the current position to clear the end-of-file flag.
	   The next read can then pick up any lines appended to the script. */
	fseek(port_window_script.file, ftell(port_window_script.file), SEEK_SET);
	fflush(stderr);
}

/* Read the new lines of a followed file, at most once every
   PORT_WINDOW_SCRIPT_LOOK seconds. Do nothing if no file is followed.
   Once every step is made, new ones take their places. */
static void port_window_script_more(double seconds)
{
	if (!port_window_script.file || seconds - port_window_script.looked_at < PORT_WINDOW_SCRIPT_LOOK)
		return;
	port_window_script.looked_at = seconds;
	if (port_window_script.next == port_window_script.count)
		port_window_script.count = port_window_script.next = 0;
	port_window_script_lines(1);
}

void port_window_script_read(void)
{
	const char *path = port_window_setting("HALO2_PORT_WINDOW_KEY_SCRIPT");
	const char *follow = port_window_setting("HALO2_PORT_WINDOW_KEY_SCRIPT_FOLLOW");
	const int followed = follow && strcmp(follow, "1") == 0;
	char note[240];
	if (!path)
		return;
	/* (the bytes as they are, since a place in the file is asked for again) */
	port_window_script.file = fopen(path, "rb");
	port_window_script.steps = calloc(PORT_WINDOW_SCRIPT_STEPS, sizeof(*port_window_script.steps));
	if (!port_window_script.file || !port_window_script.steps)
	{
		__atomic_store_n(&port_window_script_counted.steps, -1, __ATOMIC_RELAXED);
		snprintf(note, sizeof(note), "key script: the file %.100s cannot be read; no key is scripted", path);
		port_window_note(note);
		return;
	}
	port_window_script.running = 1;
	port_window_script_lines(followed);
	fprintf(stderr, "port window: key script: %d steps read, %lu lines left out%s\n", port_window_script_counted.steps,
		port_window_script_counted.refused, followed ? "; the file is followed" : "");
	fflush(stderr);
	if (!followed)
	{
		fclose(port_window_script.file);
		port_window_script.file = NULL;
	}
}

/* ---- the steps ---- */

static void port_window_script_say(const struct port_window_step *step, const char *what,
	const struct port_window_moment *now)
{
	fprintf(stderr, "port window: key script: %.2f s (line %d, read %lu): %s%s%s\n", now->seconds, step->line, now->reads,
		step->name, step->name[0] ? " " : "", what);
	fflush(stderr);
}

static void port_window_script_press(const struct port_window_step *step, int down)
{
	if (step->input.kind == PORT_WINDOW_KEY)
		port_window_key(step->input.code, down, 1);
	else
		port_window_button(step->input.code, down, 1);
}

/* Read the script clock in the step's units, gamepad reads or seconds. */
static double port_window_script_clock(const struct port_window_moment *now, int in_reads)
{
	return in_reads ? (double)now->reads : now->seconds;
}

static int port_window_script_reached(const struct port_window_when *when, const struct port_window_moment *now)
{
	return port_window_script_clock(now, when->in_reads) >= when->value;
}

/* Remove held press i. The last press takes its slot, so the caller must
   check the same slot again. */
static void port_window_script_remove_held(int i)
{
	port_window_script.held[i] = port_window_script.held[--port_window_script.held_count];
}

/* Release each held press whose time is over. Return 1 if there was one,
   otherwise 0. */
static int port_window_script_let_go(const struct port_window_moment *now)
{
	int i = 0, any = 0;
	while (i < port_window_script.held_count)
	{
		const struct port_window_step held = port_window_script.held[i];
		if (!port_window_script_reached(&held.at, now))
		{
			i++;
			continue;
		}
		port_window_script_remove_held(i);
		port_window_script_press(&held, 0);
		port_window_script_say(&held, "up", now);
		any = 1;
	}
	return any;
}

/* whether the next step can be made now */
static int port_window_script_due(const struct port_window_step *step, const struct port_window_moment *now)
{
	struct port_window_when at = step->at;
	if (step->relative)
		at.value += port_window_script_clock(&port_window_script.made_at, at.in_reads);
	if (!port_window_script_reached(&at, now))
		return 0;
	if (step->action == PORT_WINDOW_STEP_TAP) /* Leave at least two reads between taps. The game can hold a tap longer. */
		return !port_window_script.tapped || now->reads >= port_window_script.tap_reads + 2;
	return step->action != PORT_WINDOW_STEP_PRESS || port_window_script.held_count < PORT_WINDOW_SCRIPT_HELD;
}

/* a press's end, kept until its time comes */
static void port_window_script_hold(const struct port_window_step *step, const struct port_window_moment *now)
{
	struct port_window_step *held = &port_window_script.held[port_window_script.held_count++];
	*held = *step;
	held->at = step->hold;
	held->at.value += port_window_script_clock(now, step->hold.in_reads);
}

/* Drop the pending release of a key or button that an up step lets go. */
static void port_window_script_unhold(const struct port_window_input *input)
{
	int i = 0;
	while (i < port_window_script.held_count)
		if (port_window_script.held[i].input.kind == input->kind && port_window_script.held[i].input.code == input->code)
			port_window_script_remove_held(i);
		else
			i++;
}

static void port_window_script_make(const struct port_window_step *step, const struct port_window_moment *now)
{
	char what[96];
	switch (step->action)
	{
	case PORT_WINDOW_STEP_PRESS:
		port_window_script_hold(step, now);
		port_window_script_press(step, 1);
		port_window_script_say(step, "down", now);
		break;
	case PORT_WINDOW_STEP_DOWN:
		port_window_script_press(step, 1);
		port_window_script_say(step, "down (held)", now);
		break;
	case PORT_WINDOW_STEP_UP:
		port_window_script_unhold(&step->input);
		port_window_script_press(step, 0);
		port_window_script_say(step, "up", now);
		break;
	case PORT_WINDOW_STEP_TAP:
		/* Send both events now. The player code can queue the press for a read.
		   A release step can discard it before that read. */
		port_window_script_press(step, 1);
		port_window_script_press(step, 0);
		port_window_script.tapped = 1;
		port_window_script.tap_reads = now->reads;
		port_window_script_say(step, "tap (down for one read)", now);
		break;
	case PORT_WINDOW_STEP_MOUSE:
		port_window_script.speed_x = step->x;
		port_window_script.speed_y = step->y;
		snprintf(what, sizeof(what), "the mouse at %.0f, %.0f pixels a second", step->x, step->y);
		port_window_script_say(step, what, now);
		break;
	case PORT_WINDOW_STEP_WHEEL:
	{
		const int up = step->input.code == PORT_WINDOW_WHEEL_UP;
		port_window_wheel(up ? 1 : -1, 1);
		port_window_script_say(step, up ? "the wheel up a notch" : "the wheel down a notch", now);
		break;
	}
	case PORT_WINDOW_STEP_RELEASE:
		port_window_all_up();
		port_window_script.held_count = 0;
		port_window_script.speed_x = port_window_script.speed_y = 0;
		port_window_script_say(step, "every key and button up, the mouse still", now);
		break;
	case PORT_WINDOW_STEP_CLOSE:
		port_window_script_say(step, "the window closed", now);
		port_window_on_close();
		break;
	}
}

/* Make the next step if its time has come. Return 1 if it was made,
   otherwise 0. */
static int port_window_script_next(const struct port_window_moment *now)
{
	const struct port_window_step *step = &port_window_script.steps[port_window_script.next];
	if (port_window_script.next == port_window_script.count || !port_window_script_due(step, now))
		return 0;
	port_window_script_make(step, now);
	port_window_script.made_at = *now;
	port_window_script.next++;
	__atomic_add_fetch(&port_window_script_counted.made, 1, __ATOMIC_RELAXED);
	if (port_window_script.next == port_window_script.count && !port_window_script.file)
	{
		fprintf(stderr, "port window: key script: %.2f s: the last step is made (%d steps)\n", now->seconds,
			port_window_script.count);
		fflush(stderr);
	}
	return 1;
}

int port_window_script_run(double seconds, unsigned long reads)
{
	const struct port_window_moment now = {seconds, reads};
	int any;
	if (!port_window_script.running)
		return 0;
	port_window_script_more(seconds);
	if (!port_window_script_counted.steps)
		return 0;
	/* the mouse's motion since it was last given, in parts of a pixel too, so the
	   speed that the window measures is the script's and not a rounding of it */
	if (port_window_script.speed_x != 0 || port_window_script.speed_y != 0)
		port_window_moved(port_window_script.speed_x * (seconds - port_window_script.moved_at),
			port_window_script.speed_y * (seconds - port_window_script.moved_at), 1);
	port_window_script.moved_at = seconds;
	do
	{
		any = port_window_script_let_go(&now);
		any |= port_window_script_next(&now);
	} while (any);
	return 1;
}
