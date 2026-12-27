/* port/runtime/gamepad_script.c: the scripted gamepad, a text file of timed
   steps played into the game's gamepad ports (input.c). docs/gamepad_script.md
   has the file's form, gamepad_script_lines.h reads it, and
   gamepad_script_screens.h finds the game's screen in front.

   The file becomes a list of steps; a press is two of them, its down and its
   up. A step waits for its time on one of four clocks, for the step before
   it, for a screen of the game or for players. Two threads make the steps
   that are due, under one lock: the script's own, and the game's just before
   it reads a gamepad. The script's thread also reads the lines that are added
   to a followed file.

   Start at port_script_start_once to see how the script gets its first
   pad. Both port_script_thread and port_script_before_read call
   port_script_make_all_due to run the steps due on each clock. */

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
#include "monotonic.h"
#include "host_settings.h"
#include "host_faults.h" /* port_host_fault_stack */
#include "gamepad_script_lines.h"
#include "gamepad_script_screens.h"

#define PORT_SCRIPT_POLL 0.002      /* how often the thread looks again while
                                       a tap waits on the game */
#define PORT_SCRIPT_READS_POLL 0.01 /* and while a step waits on the reads */
#define PORT_SCRIPT_GAME_POLL 0.01  /* or on the game's ticks or levels */
#define PORT_SCRIPT_LEVELS_POLL 0.05 /* how often the levels are counted
                                       when nothing waits on them yet */
#define PORT_SCRIPT_FOLLOW_POLL 0.05 /* how often a followed file is read */
#define PORT_SCRIPT_LONGEST_SLEEP 3600.0 /* a step's time may be more than a
                                            sleep can last (inf is a number) */
#define PORT_SCRIPT_WAIT_TOLD 30.0  /* how often the log says what a step
                                       that waits for a screen waits for */

/* ---- the game's ticks and levels ---- */

/* The game's pointer to its time globals (include/globals.h,
   s_game_time_globals), null until the game's start-up has made them. Their
   first byte (active) is set while a level runs, and the long at +8
   (game_time) counts the level's ticks: game_time_globals_initialize sets
   both at a level's start, and game_time_stop clears the byte at its end.

   The pointer has the game's Microsoft name for it and is defined here
   weakly, as null. In the game the game's own definition takes its place; a
   program without the game, such as the runtime's tests, links with this one.
   It is no weak reference, since GNU ld takes the "@@" in the name for a
   symbol's version and stops at one that nobody defines. A game that GCC
   built has another name for the pointer, so there this one stays null. */
volatile port_game_address port_script_game_time __asm__("?g_game_time_globals@@3PAUs_game_time_globals@@A")
	__attribute__((weak)) = 0;
#define PORT_SCRIPT_GAME_TICK 8 /* game_time's offset in the globals */
#define PORT_SCRIPT_GAME_RATE 2 /* the ticks a second (a short) */
#define PORT_SCRIPT_GAME_SCALE 12 /* the game's speed scale (a float) */
/* A level's start: its first second, at the game's own 30 ticks a second. A
   tick count that goes back into these ticks is a level begun again: after an
   opening scene the game restores the state it saved in the level's first
   ticks. In a full run the only such restore takes the count from 6,416
   back to 1. Without the extra allowance, whether a restore to ticks 2 to 4
   counts as a new level can depend on when the script checks the clock. */
#define PORT_SCRIPT_LEVEL_START_TICKS 30

/* ---- running it ---- */

/* the script and its gamepads, shared by the script's thread and the
   game's reads (port_script_before_read), under port_script_lock; the
   lock is taken before input.c's, never after */
static pthread_mutex_t port_script_lock = PTHREAD_MUTEX_INITIALIZER;
static struct port_script port_script_running;
static const char *port_script_path;  /* the start's own copy of the name */
static struct timespec port_script_start_time;
static int port_script_follow;
static long port_script_offset;  /* a followed file: the end of its last whole line */
static int port_script_lines;    /* its lines so far */
static int port_script_first;    /* every step before it is made */
/* the port the script's start gave (port_gamepad_script_port, read with
   no lock): the first, or -1 when the file could not be read; written
   once, by the start */
#define PORT_SCRIPT_NOT_STARTED (-2)
static int port_script_started_port = PORT_SCRIPT_NOT_STARTED;
/* the ports the script owns once started (port_gamepad_script_ports, read
   with no lock): the first, and every pad its steps have named so far */
static unsigned port_script_owned;
/* the game's reads of the first port since the script started: calls of
   port_script_before_read for it */
static unsigned long port_script_reads;
/* the game's ticks and levels as the script has counted them: ticks since
   its start, levels begun since its start, whether a level runs now, the
   level's tick last seen, and the ticks counted at the level's tick 0 */
static int port_script_game_seen, port_script_in_level, port_script_levels;
static double port_script_ticks, port_script_level_base;
static long port_script_level_tick;
/* when the script last looked at them (its seconds; below 0 before the
   first look) */
static double port_script_last_look = -1.0;

struct port_script_state
{
	unsigned short buttons;
	unsigned char analog[PORT_ANALOG_COUNT];
	short sticks[4];
	int plugged;
	int begun;       /* a step other than drop has run (the first pad: from the start) */
};

static struct port_script_state port_script_pads[PORT_SCRIPT_PADS];
/* the taps, for each pad: the lines of the buttons still down until the
   game's read (by button, 0 for none; a line, not a step, since a followed
   file's steps move when they grow), and the buttons, by bit, of the last
   ones whose release waits for a read too (a next tap waits for it, and so
   does a press of the same button) */
static int port_script_tapped[PORT_SCRIPT_PADS][PORT_SCRIPT_BUTTONS];
static int port_script_taps_down[PORT_SCRIPT_PADS];
static unsigned port_script_release_unread[PORT_SCRIPT_PADS];

/* a focus step's order: this pad's direction pad brings the focus of this
   screen's list to this row; its line, 0 for no order */
static struct
{
	int line, pad, screen, row;
} port_script_focus;

static double port_script_now(void)
{
	struct timespec now = port_monotonic_time();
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

/* Estimate the most ticks the game can run in SECONDS of host time.
   Follow game_time_compute_frame_ticks in src/game_time.cpp.
   - Multiply the elapsed time by the game's ticks per second and speed
     scale. Use 30 ticks per second if either value is missing or zero.
   - Add one tick for the fraction a frame carries into the next.
   - Allow one extra frame because it may begin before the last look.
     Its limit is twice the speed scale clamped to the range 1 to 5.
   In a network game or a cutscene a frame can run more ticks. */
static double port_script_ticks_within(const unsigned char *globals, double seconds)
{
	short per_second = __atomic_load_n((const short *)(globals + PORT_SCRIPT_GAME_RATE), __ATOMIC_RELAXED);
	float scale;
	__atomic_load((const float *)(globals + PORT_SCRIPT_GAME_SCALE), &scale, __ATOMIC_RELAXED);
	double pace = per_second > 0 && scale > 0.0f ? (double)per_second * (double)scale : 30.0;
	double frame = scale >= 1.0f ? (scale <= 5.0f ? (double)scale : 5.0) : 1.0;
	return pace * (seconds > 0 ? seconds : 0.0) + 1.0 + 2.0 * frame;
}

/* how a level was seen to begin */
enum port_script_beginning
{
	PORT_SCRIPT_GOES_ON,          /* none began */
	PORT_SCRIPT_SET_UP,           /* the globals set up after none ran */
	PORT_SCRIPT_END_NOT_SEEN,     /* a new level, the last one's end not seen */
	PORT_SCRIPT_START_RESTORED    /* a state saved at the level's start restored */
};

/* A level began, seen at its tick TICK: its ticks so far count, but not those
   of a level that ran before the script started. SINCE: the seconds since the
   last look. The lock is held. */
static void port_script_level_begins(enum port_script_beginning how, long tick, double now, double since)
{
	const long before = port_script_level_tick;
	if (port_script_game_seen && tick > 0)
		port_script_ticks += (double)tick;
	port_script_in_level = 1;
	port_script_levels++;
	port_script_level_base = port_script_ticks - (double)tick;
	if (how == PORT_SCRIPT_END_NOT_SEEN)
		fprintf(stderr, "port runtime: gamepad script: %.2f s: level %d began (the game's tick count back to %ld "
			"from %ld in %.3f s, no more than the game runs in that time: the last level's end not seen; "
			"%.0f ticks counted)\n", now, port_script_levels, tick, before, since, port_script_ticks);
	else if (how == PORT_SCRIPT_START_RESTORED)
		fprintf(stderr, "port runtime: gamepad script: %.2f s: level %d began (the game's tick count back to %ld "
			"from %ld in %.3f s, within a level's first %d ticks: a state saved at the level's start restored, "
			"the play's start after an opening; %.0f ticks counted)\n", now, port_script_levels, tick, before,
			since, PORT_SCRIPT_LEVEL_START_TICKS, port_script_ticks);
	else
		fprintf(stderr, "port runtime: gamepad script: %.2f s: level %d began (the game's tick count set up "
			"again; its tick %ld when seen, %.0f ticks counted)\n", now, port_script_levels, tick,
			port_script_ticks);
}

/* the game's ticks and levels brought up to now. A level begins:
   - when a level runs and none did at the last look;
   - when the last level's end and this one's start both came between two
     looks: the tick count goes back to no more than the game can have run
     since the last look;
   - when the game restores the state it saved at the level's start, as it
     does after an opening scene: the tick count goes back to no more than
     PORT_SCRIPT_LEVEL_START_TICKS above that.
   A tick count that grows adds to the ticks. One that goes back to a later
   place is a checkpoint restored: it adds nothing, and the log says so. The
   lock is held. */
static void port_script_game_look(void)
{
	const port_game_address address = __atomic_load_n(&port_script_game_time, __ATOMIC_ACQUIRE);
	const unsigned char *globals = PORT_LOAD(const unsigned char *, address);
	const double now = port_script_now();
	const double since = port_script_last_look >= 0 ? now - port_script_last_look : 0.0;
	enum port_script_beginning how = PORT_SCRIPT_GOES_ON;
	long tick;
	port_script_last_look = now;
	if (!globals || !__atomic_load_n(globals, __ATOMIC_ACQUIRE))
	{
		port_script_in_level = 0;
		port_script_game_seen = 1;
		return;
	}
	tick = port_script_long(globals, PORT_SCRIPT_GAME_TICK);
	if (!port_script_in_level)
		how = PORT_SCRIPT_SET_UP;
	else if (tick < port_script_level_tick)
	{
		const double within = port_script_ticks_within(globals, since);
		if ((double)tick <= within)
			how = PORT_SCRIPT_END_NOT_SEEN;
		else if ((double)tick <= (double)PORT_SCRIPT_LEVEL_START_TICKS + within)
			how = PORT_SCRIPT_START_RESTORED;
		else
			fprintf(stderr, "port runtime: gamepad script: %.2f s: the game's tick count went back to %ld from %ld in "
				"%.3f s, past a level's first %d ticks: a saved state restored, not a new level (level %d goes on; "
				"%.0f ticks counted)\n", now, tick, port_script_level_tick, since, PORT_SCRIPT_LEVEL_START_TICKS,
				port_script_levels, port_script_ticks);
	}
	if (how != PORT_SCRIPT_GOES_ON)
		port_script_level_begins(how, tick, now, since);
	else if (tick > port_script_level_tick)
		port_script_ticks += (double)(tick - port_script_level_tick);
	port_script_level_tick = tick;
	port_script_game_seen = 1;
}

/* whether the script keeps count of the game's levels: it has a step timed
   on them or on the ticks, or more lines may come */
static int port_script_counts_game(const struct port_script *script)
{
	return script->game_steps > 0 || port_script_follow;
}

static short port_script_axis(double value)
{
	double scaled = value * 32767.0;
	return (short)(scaled < 0 ? scaled - 0.5 : scaled + 0.5);
}

static void PORT_HOST_CALL port_script_before_read(int port);

/* a pad into its port: plugged in, with the call before its reads */
static void port_script_plug(int pad)
{
	port_gamepad_connect(pad);
	port_gamepad_port_calls(pad, port_script_before_read);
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
		state->sticks[step->target.stick * 2] = port_script_axis(step->x);
		state->sticks[step->target.stick * 2 + 1] = port_script_axis(step->y);
		break;
	case PORT_SCRIPT_RELEASE:
		state->buttons = 0;
		memset(state->analog, 0, sizeof(state->analog));
		memset(state->sticks, 0, sizeof(state->sticks));
		break;
	case PORT_SCRIPT_UNPLUG:
		if (state->plugged)
			port_gamepad_disconnect(step->pad); /* also drops the call before a read */
		state->plugged = 0;
		break;
	case PORT_SCRIPT_PLUG:
		if (!state->plugged)
			port_script_plug(step->pad);
		state->plugged = 1;
		break;
	case PORT_SCRIPT_MARK:
	case PORT_SCRIPT_DROP:
	case PORT_SCRIPT_FOCUS:
		break;
	}
}

/* The first pad needs no number in the log. */
static void port_script_pad_prefix(char *text, size_t size, int pad)
{
	if (pad == PORT_SCRIPT_PORT)
		text[0] = 0;
	else
		snprintf(text, size, "pad %d: ", pad + 1);
}

static void port_script_describe(const struct port_script_step *step, char *text, size_t size)
{
	char pad[16];
	port_script_pad_prefix(pad, sizeof(pad), step->pad);
	switch (step->action)
	{
	case PORT_SCRIPT_DOWN:
		if (port_script_buttons[step->button].analog >= 0 && step->x < 1)
			snprintf(text, size, "%s%s down %.2f", pad, port_script_buttons[step->button].name, step->x);
		else
			snprintf(text, size, "%s%s down", pad, port_script_buttons[step->button].name);
		break;
	case PORT_SCRIPT_UP:
		snprintf(text, size, "%s%s up", pad, port_script_buttons[step->button].name);
		break;
	case PORT_SCRIPT_TAP:
		snprintf(text, size, "%s%s tap (down for one read of the game)", pad, port_script_buttons[step->button].name);
		break;
	case PORT_SCRIPT_STICK:
		snprintf(text, size, "%s%s stick %.2f %.2f", pad, step->target.stick ? "right" : "left", step->x, step->y);
		break;
	case PORT_SCRIPT_RELEASE:
		snprintf(text, size, "%srelease", pad);
		break;
	case PORT_SCRIPT_UNPLUG:
		snprintf(text, size, "%sunplug", pad);
		break;
	case PORT_SCRIPT_PLUG:
		snprintf(text, size, "%splug", pad);
		break;
	case PORT_SCRIPT_MARK:
		snprintf(text, size, "%smark", pad);
		break;
	case PORT_SCRIPT_DROP:
		/* port_script_drop describes the steps it canceled. */
		break;
	case PORT_SCRIPT_FOCUS:
		snprintf(text, size, "%sfocus to row %d", pad, step->target.focus_row);
		break;
	}
}

static void port_script_send(int pad)
{
	const struct port_script_state *state = &port_script_pads[pad];
	if (state->plugged)
		port_gamepad_set_state(pad, state->buttons, state->analog, state->sticks[0], state->sticks[1],
			state->sticks[2], state->sticks[3]);
}

/* a pad's first step other than drop plugs it in, unless the step plugs or unplugs it
   itself; a port another source has plugged in already is shared, and the
   log says so. The lock is held. */
static void port_script_begin_pad(const struct port_script_step *step, double now)
{
	struct port_script_state *state = &port_script_pads[step->pad];
	if (state->begun)
		return;
	state->begun = 1;
	if (step->action == PORT_SCRIPT_PLUG || step->action == PORT_SCRIPT_UNPLUG)
		return;
	if (port_gamepad_connected(step->pad))
		fprintf(stderr, "port runtime: gamepad script: %.2f s (line %d): port %d has another source's gamepad "
			"(a window's, or one plugged in before the script started): pad %d shares it\n", now, step->line,
			step->pad + 1, step->pad + 1);
	else
		fprintf(stderr, "port runtime: gamepad script: %.2f s (line %d): pad %d plugged in (its first step)\n",
			now, step->line, step->pad + 1);
	port_script_plug(step->pad);
	state->plugged = 1;
}

/* a clock's count now */
static double port_script_clock_now(int clock, double seconds)
{
	switch (clock)
	{
	case PORT_SCRIPT_SECONDS:
		return seconds;
	case PORT_SCRIPT_READS:
		return (double)port_script_reads;
	case PORT_SCRIPT_TICKS:
		return port_script_ticks;
	default:
		return (double)port_script_levels;
	}
}

/* Record all four clocks for steps that will count from this moment. */
static void port_script_save_clocks(double times[PORT_SCRIPT_CLOCKS], double now)
{
	int clock;
	for (clock = 0; clock < PORT_SCRIPT_CLOCKS; clock++)
		times[clock] = port_script_clock_now(clock, now);
}

/* Mark the step complete and record the current time on each clock.
   For a step timed in levels, port_script_make then sets the recorded
   tick count to the start of the level. A later step that counts ticks
   from this step starts at the level's tick zero. */
static void port_script_note_made(struct port_script_step *step, double now)
{
	step->made = 1;
	port_script_save_clocks(step->made_at, now);
}

/* Run the drop at AT and write its description for the log. Cancel
   pending steps from earlier lines for this pad. Keep the release of
   any press that took effect, or the button would stay down. Canceled
   steps count as completed now without changing the pad. The caller
   holds the script lock. */
static void port_script_drop(struct port_script *script, int at, double now, char *text, size_t size)
{
	const struct port_script_step *drop = &script->steps[at];
	int i, count = 0, kept = 0, first_line = 0, last_line = 0;
	char pad[16];
	for (i = port_script_first; i < at; i++)
	{
		struct port_script_step *step = &script->steps[i];
		const struct port_script_step *before = i > 0 ? &script->steps[i - 1] : NULL;
		if (step->made || step->pad != drop->pad)
			continue;
		if (step->action == PORT_SCRIPT_UP && before && before->line == step->line &&
			before->action == PORT_SCRIPT_DOWN && before->made && !before->dropped)
		{
			kept++;
			continue;
		}
		port_script_note_made(step, now);
		step->dropped = 1;
		if (!count)
			first_line = step->line;
		last_line = step->line;
		count++;
	}
	port_script_pad_prefix(pad, sizeof(pad), drop->pad);
	if (!count)
		snprintf(text, size, "%sdrop (no step of the lines before it waits)%s", pad,
			kept ? "; a press's release kept" : "");
	else
		snprintf(text, size, "%sdrop (%d step%s not made yet dropped, of lines %d to %d)%s", pad, count,
			count == 1 ? "" : "s", first_line, last_line, kept ? "; a press's release kept" : "");
}

/* Set the times of steps that count from an earlier step. On the same
   clock, add the offset to the earlier step's scheduled time as soon
   as it is known. Otherwise wait for that step to finish and add the
   offset to the time recorded for the new step's clock. */
static void port_script_resolve(struct port_script *script)
{
	int i;
	/* Every anchor precedes its step, so one pass resolves the whole chain. */
	for (i = port_script_first; i < script->count; i++)
	{
		struct port_script_step *step = &script->steps[i];
		const struct port_script_step *before;
		if (step->resolved || step->wait)
			continue; /* (a waiting step: port_script_look_waiting) */
		before = &script->steps[step->anchor];
		if (before->resolved && before->clock == step->clock)
			step->at = before->at + step->offset;
		else if (before->made)
			step->at = before->made_at[step->clock] + step->offset;
		else
			continue;
		step->resolved = 1;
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

/* whether a step still to be made waits on the game: on its reads, or with
   GAME on its ticks or levels. A step whose time is not known yet may come to
   wait on any of them, so it counts for both */
static int port_script_waits_on(const struct port_script *script, int game)
{
	int i;
	for (i = port_script_first; i < script->count; i++)
	{
		const struct port_script_step *step = &script->steps[i];
		if (step->made)
			continue;
		if (!step->resolved)
			return 1;
		if (game ? step->clock == PORT_SCRIPT_TICKS || step->clock == PORT_SCRIPT_LEVELS :
			step->clock == PORT_SCRIPT_READS)
			return 1;
	}
	return 0;
}

/* True if there are enough players or the requested screen is ready with the requested row in focus. */
static int port_script_wait_satisfied(const struct port_script_step *step, const struct port_script_front *front,
	int players)
{
	if (step->wait == PORT_SCRIPT_WAIT_PLAYERS)
		return players >= (int)step->wanted;
	return front->ready && front->screen == (int)step->wanted && (!step->wait_row || front->row == step->wait_row);
}

static void port_script_say_front(const struct port_script_front *front, char *text, size_t size)
{
	if (front->screen < 0)
		snprintf(text, size, "no screen is in front");
	else if (front->row)
		snprintf(text, size, "screen 0x%x is in front, its focus on row %d of %d%s", (unsigned)front->screen, front->row,
			front->rows, front->ready ? "" : ", opening or closing");
	else
		snprintf(text, size, "screen 0x%x is in front%s", (unsigned)front->screen,
			front->ready ? "" : ", opening or closing");
}

/* Skip the optional "maybe" line at AT when the next required screen
   appears first. Mark every step on the line complete now, including
   both steps of a press. The next line can count its time from here. */
static void port_script_pass_over(struct port_script *script, int at, double now, int screen)
{
	int line = script->steps[at].line;
	fprintf(stderr, "port runtime: gamepad script: %.2f s (line %d): passed over (screen 0x%x is there without its own)\n", now,
		line, (unsigned)screen);
	for (; at < script->count && script->steps[at].line == line; at++)
	{
		struct port_script_step *step = &script->steps[at];
		port_script_note_made(step, now);
		step->at = step->made_at[step->clock];
		step->resolved = step->dropped = 1;
	}
	port_script_resolve(script);
}

/* the log's word, every half a minute, on a step that still waits */
static void port_script_say_waits(struct port_script_step *step, const struct port_script_front *front, int players,
	double now)
{
	char text[128], wanted[64];
	if (step->waits_since <= 0)
		step->waits_since = now;
	if (now - step->waits_since < PORT_SCRIPT_WAIT_TOLD * (step->told + 1))
		return;
	step->told++;
	port_script_say_front(front, text, sizeof(text));
	if (step->wait == PORT_SCRIPT_WAIT_PLAYERS)
	{
		fprintf(stderr, "port runtime: gamepad script: %.2f s (line %d): still waits for %u players (%d are there; %s)\n",
			now, step->line, step->wanted, players, text);
		return;
	}
	if (step->wait_row)
		snprintf(wanted, sizeof(wanted), "row %d of screen 0x%x", step->wait_row, step->wanted);
	else
		snprintf(wanted, sizeof(wanted), "screen 0x%x", step->wanted);
	fprintf(stderr, "port runtime: gamepad script: %.2f s (line %d): still waits for %s (%s)\n", now, step->line,
		wanted, text);
}

/* whether the screen in front is already the one the script waits for after the
   maybe at AT: then the maybe's own did not come */
static int port_script_next_is_there(const struct port_script *script, int at, const struct port_script_front *front)
{
	int i;
	for (i = at + 1; i < script->count; i++)
		if (script->steps[i].wait == PORT_SCRIPT_WAIT_SCREEN && !script->steps[i].maybe)
			return front->ready && front->screen == (int)script->steps[i].wanted;
	return 0;
}

/* Check screen and player waits just before the game reads the first pad.
   A wait can start once the first step of the preceding script line
   is complete, if there is one. A press on that line can still be down.
   When the condition holds, use this read as the step's time.
   The caller holds the script lock. */
static void port_script_look_waiting(struct port_script *script)
{
	struct port_script_front front;
	int i, looked = 0, players = 0;
	const double now = port_script_now();
	for (i = port_script_first; i < script->count; i++)
	{
		struct port_script_step *step = &script->steps[i];
		if (!step->wait || step->made || step->resolved || (step->anchor >= 0 && !script->steps[step->anchor].made))
			continue;
		if (!looked)
		{
			if (port_gamepad_film_shown())
				return; /* the buttons are the film's */
			port_script_look_front(&front);
			players = port_script_players();
			looked = 1;
		}
		if (port_script_wait_satisfied(step, &front, players))
		{
			step->at = (double)port_script_reads;
			step->resolved = 1;
		}
		else if (step->maybe && port_script_next_is_there(script, i, &front))
		{
			port_script_pass_over(script, i, now, front.screen);
			i = port_script_first - 1; /* the next one waits for its own now */
		}
		else
			port_script_say_waits(step, &front, players, now);
	}
}

/* whether a pad's last tap waits for a read of the game's: of its press, or of
   its release. One that is out is not read, and nothing waits for it */
static int port_script_tap_waits(int pad)
{
	return port_script_pads[pad].plugged && (port_script_taps_down[pad] || port_script_release_unread[pad]);
}

/* whether a step has to wait for the last tap on its pad to be pressed,
   released and read: a tap does, and a press of the same button, which the
   tap's release would end */
static int port_script_step_waits(const struct port_script_step *step)
{
	const int pad = step->pad;
	if (step->action == PORT_SCRIPT_DOWN)
		return port_script_pads[pad].plugged &&
			(port_script_tapped[pad][step->button] || port_script_release_unread[pad] >> step->button & 1);
	return step->action == PORT_SCRIPT_TAP && port_script_tap_waits(pad);
}

/* Does this unfinished step belong to the group due at this clock reading? */
static inline int port_script_due_at(const struct port_script_step *step, int clock, double at)
{
	return !step->made && step->resolved && step->clock == clock && step->at == at;
}

/* whether one of the steps of CLOCK's time AT has to wait for a tap */
static int port_script_taps_wait(struct port_script *script, int clock, double at)
{
	int i, waits = 0;
	for (i = port_script_first; i < script->count; i++)
	{
		struct port_script_step *step = &script->steps[i];
		if (port_script_due_at(step, clock, at) && port_script_step_waits(step))
			waits = step->waited = 1;
	}
	return waits;
}

/* the log's line for a step just made: when, by the clock or the wait it was
   made on, and WHAT it did */
static void port_script_tell(const struct port_script_step *step, double now, const char *what)
{
	char when[80] = "";
	if (step->wait == PORT_SCRIPT_WAIT_SCREEN)
		snprintf(when, sizeof(when), ", read %lu, screen 0x%x", port_script_reads + 1, step->wanted);
	else if (step->wait == PORT_SCRIPT_WAIT_PLAYERS)
		snprintf(when, sizeof(when), ", read %lu, %u players", port_script_reads + 1, step->wanted);
	else if (step->clock == PORT_SCRIPT_READS)
		snprintf(when, sizeof(when), ", read %lu", port_script_reads + 1);
	else if (step->clock == PORT_SCRIPT_TICKS)
		snprintf(when, sizeof(when), ", tick %ld of level %d", port_script_level_tick, port_script_levels);
	else if (step->clock == PORT_SCRIPT_LEVELS)
		snprintf(when, sizeof(when), ", level %d, its tick %ld", port_script_levels, port_script_level_tick);
	fprintf(stderr, "port runtime: gamepad script: %.2f s (line %d%s): %s\n", now, step->line, when, what);
}

/* the taps that wait for the game's read, after a step: a tap is one more; an
   up or a release of a tapped button ends its tap */
static void port_script_count_taps(const struct port_script_step *step)
{
	int *tapped = port_script_tapped[step->pad];
	int button;
	if (step->action == PORT_SCRIPT_TAP && !tapped[step->button])
	{
		tapped[step->button] = step->line;
		port_script_taps_down[step->pad]++;
	}
	if (step->action != PORT_SCRIPT_UP && step->action != PORT_SCRIPT_RELEASE)
		return;
	for (button = 0; button < PORT_SCRIPT_BUTTONS; button++)
		if (tapped[button] && (step->action == PORT_SCRIPT_RELEASE || button == step->button))
		{
			tapped[button] = 0;
			port_script_taps_down[step->pad]--;
		}
}

/* the step at AT is made. The answer: whether to try to send its pad's state */
static int port_script_make(struct port_script *script, int at, double now)
{
	struct port_script_step *step = &script->steps[at];
	const int sends = step->action != PORT_SCRIPT_DROP;
	char what[160];
	if (step->action != PORT_SCRIPT_MARK && port_script_focus.line && port_script_focus.pad == step->pad)
		port_script_focus.line = 0; /* the pad does something else now */
	if (sends)
	{
		port_script_begin_pad(step, now);
		port_script_apply(&port_script_pads[step->pad], step);
		port_script_describe(step, what, sizeof(what));
	}
	else
		/* the pad itself untouched: not plugged in, nothing sent */
		port_script_drop(script, at, now, what, sizeof(what));
	if (step->action == PORT_SCRIPT_FOCUS)
	{
		port_script_focus.line = step->line;
		port_script_focus.pad = step->pad;
		port_script_focus.row = step->target.focus_row;
		port_script_focus.screen = -1; /* the first ready screen seen by port_script_move_focus */
	}
	port_script_tell(step, now, what);
	port_script_note_made(step, now);
	if (step->clock == PORT_SCRIPT_LEVELS)
		step->made_at[PORT_SCRIPT_TICKS] = port_script_level_base;
	if (step->waited && at + 1 < script->count && step[1].line == step->line)
	{
		/* a press that had to wait keeps its whole hold: its release counts from here */
		step[1].at = step->made_at[step[1].clock] + (step[1].resolved ? step[1].at - step->at : step[1].offset);
		step[1].resolved = 1;
	}
	port_script_count_taps(step);
	return sends;
}

/* Run the steps due on one clock. Send one state per pad for all steps
   due at the same time. The clocks count seconds elapsed, reads of the
   first pad, game ticks and levels begun. Use the latest counts for
   ticks and levels. Run steps timed in reads only just before the game
   reads the first pad. The caller holds the script lock. */
static void port_script_make_due(struct port_script *script, int clock, int before_read)
{
	int next;
	while ((next = port_script_next(script, clock)) >= 0)
	{
		const double at = script->steps[next].at, now = port_script_now();
		unsigned changed = 0;
		int i, pad;
		if ((clock == PORT_SCRIPT_READS && !before_read) || port_script_clock_now(clock, now) < at)
			return;
		if (port_script_taps_wait(script, clock, at))
			return;
		for (i = next; i < script->count; i++)
		{
			const struct port_script_step *step = &script->steps[i];
			if (port_script_due_at(step, clock, at) && port_script_make(script, i, now))
				changed |= 1u << step->pad;
		}
		while (port_script_first < script->count && script->steps[port_script_first].made)
			port_script_first++;
		port_script_resolve(script);
		for (pad = 0; pad < PORT_SCRIPT_PADS; pad++)
			if (changed & (1u << pad))
				port_script_send(pad);
	}
}

/* every clock's due steps, the game's looked at first when the script
   counts it; the reads' only just before a read of the first pad. The lock
   is held. */
static void port_script_make_all_due(struct port_script *script, int first_pad_read)
{
	if (port_script_counts_game(script))
		port_script_game_look();
	port_script_make_due(script, PORT_SCRIPT_SECONDS, first_pad_read);
	port_script_make_due(script, PORT_SCRIPT_READS, first_pad_read);
	port_script_make_due(script, PORT_SCRIPT_LEVELS, first_pad_read);
	port_script_make_due(script, PORT_SCRIPT_TICKS, first_pad_read);
}

/* the taps' part of each look: a tap's button goes up once the game has
   read its pad's state with it down, and its release is what the game must
   read next. The lock is held. */
static void port_script_taps(void)
{
	int pad, b;
	for (pad = 0; pad < PORT_SCRIPT_PADS; pad++)
	{
		if (port_script_taps_down[pad] && port_gamepad_state_read(pad))
		{
			char prefix[16];
			port_script_pad_prefix(prefix, sizeof(prefix), pad);
			for (b = 0; b < PORT_SCRIPT_BUTTONS; b++)
			{
				struct port_script_step up;
				if (!port_script_tapped[pad][b])
					continue;
				memset(&up, 0, sizeof(up));
				up.action = PORT_SCRIPT_UP;
				up.pad = pad;
				up.button = b;
				port_script_apply(&port_script_pads[pad], &up);
				fprintf(stderr, "port runtime: gamepad script: %.2f s (line %d): %s%s up (read by the game)\n",
					port_script_now(), port_script_tapped[pad][b], prefix, port_script_buttons[b].name);
				port_script_tapped[pad][b] = 0;
				port_script_release_unread[pad] |= 1u << b;
			}
			port_script_taps_down[pad] = 0;
			port_script_send(pad);
		}
		else if (port_script_release_unread[pad] && port_gamepad_state_read(pad))
			port_script_release_unread[pad] = 0;
	}
}

static int port_script_any_tap_waits(void)
{
	int pad;
	for (pad = 0; pad < PORT_SCRIPT_PADS; pad++)
		if (port_script_tap_waits(pad))
			return 1;
	return 0;
}

static int port_script_any_tap_down(void)
{
	int pad;
	for (pad = 0; pad < PORT_SCRIPT_PADS; pad++)
		if (port_script_pads[pad].plugged && port_script_taps_down[pad])
			return 1;
	return 0;
}

/* a focus step's order, just before a read of the first pad: one tap of the
   direction pad towards its row, when the last tap is over and the screen
   takes buttons. A row that is not there yet is waited for. The lock is
   held. */
static void port_script_move_focus(void)
{
	struct port_script_front front;
	struct port_script_step tap;
	int pad = port_script_focus.pad;
	if (!port_script_focus.line || !port_script_pads[pad].plugged || port_script_tap_waits(pad) ||
		port_gamepad_film_shown())
		return;
	port_script_look_front(&front);
	if (!front.ready)
		return;
	if (port_script_focus.screen == -1)
		port_script_focus.screen = front.screen;
	if (front.screen != port_script_focus.screen)
	{
		port_script_focus.line = 0;
		return;
	}
	if (!front.row || front.row == port_script_focus.row || port_script_focus.row > front.rows)
		return;
	memset(&tap, 0, sizeof(tap));
	tap.action = PORT_SCRIPT_TAP;
	tap.pad = pad;
	tap.line = port_script_focus.line;
	tap.x = 1.0;
	tap.button = port_script_button(front.row < port_script_focus.row ? "dpad-down" : "dpad-up");
	port_script_apply(&port_script_pads[pad], &tap);
	port_script_count_taps(&tap);
	port_script_send(pad);
	fprintf(stderr, "port runtime: gamepad script: %.2f s (line %d): the focus is on row %d of %d: %s tap\n", port_script_now(),
		port_script_focus.line, front.row, front.rows, port_script_buttons[tap.button].name);
}

/* the runtime's call before each of the game's reads of a scripted pad's
   port (port_gamepad_port_calls), on the game's thread: a tap read once
   goes up before this read, and the steps due by now, those timed in
   reads among them before a read of the first pad, are made so this read
   sees them */
static void PORT_HOST_CALL port_script_before_read(int port)
{
	pthread_mutex_lock(&port_script_lock);
	port_script_taps();
	if (port == PORT_SCRIPT_PORT)
		port_script_look_waiting(&port_script_running);
	port_script_make_all_due(&port_script_running, port == PORT_SCRIPT_PORT);
	if (port == PORT_SCRIPT_PORT)
	{
		port_script_move_focus();
		port_script_reads++;
	}
	pthread_mutex_unlock(&port_script_lock);
}

/* the lines added to a followed file since it was last read: a now counts
   from this moment, and so does a +TIME on the first of them. The lock is
   held. */
static void port_script_take_added(struct port_script *script, const char *added, long size)
{
	const double now = port_script_now();
	const int before = script->count;
	long used = 0;
	if (port_script_counts_game(script))
		port_script_game_look();
	script->previous = -1;
	port_script_save_clocks(script->base, now);
	port_script_take_text(script, port_script_path, added, size, &used, &port_script_lines, 1);
	port_script_offset += used;
	__atomic_store_n(&port_script_owned, 1u << PORT_SCRIPT_PORT | script->pads, __ATOMIC_RELEASE);
	if (script->count > before)
		fprintf(stderr, "port runtime: gamepad script: %.2f s: %d more steps read (up to line %d)\n", now,
			script->count - before, port_script_lines);
}

/* When the thread looks again: at the next step in seconds, or sooner:
   - after PORT_SCRIPT_POLL while a tap waits for the game's read;
   - after PORT_SCRIPT_READS_POLL while a step waits on the reads, since what
     follows it may count in seconds;
   - after PORT_SCRIPT_GAME_POLL while a step waits on the game's ticks or
     levels, and after PORT_SCRIPT_LEVELS_POLL to count them for later steps.
   The lock is held. */
static double port_script_next_look(const struct port_script *script)
{
	const int next = port_script_next(script, PORT_SCRIPT_SECONDS);
	const double now = port_script_now();
	const double longest = now + PORT_SCRIPT_LONGEST_SLEEP;
	double wake = next >= 0 && script->steps[next].at < longest ? script->steps[next].at : longest;
	if (wake <= now || port_script_any_tap_waits())
		return wake > now && wake < now + PORT_SCRIPT_POLL ? wake : now + PORT_SCRIPT_POLL;
	if (port_script_waits_on(script, 0) && wake > now + PORT_SCRIPT_READS_POLL)
		wake = now + PORT_SCRIPT_READS_POLL;
	if (port_script_counts_game(script))
	{
		const double poll = port_script_waits_on(script, 1) ? PORT_SCRIPT_GAME_POLL : PORT_SCRIPT_LEVELS_POLL;
		if (wake > now + poll)
			wake = now + poll;
	}
	return wake;
}

static void *port_script_thread(void *unused)
{
	struct port_script *script = &port_script_running;
	double next_follow = 0;
	(void)unused;
	port_host_fault_stack(); /* a stack overflow here is reported too */
	for (;;)
	{
		const int follow_now = port_script_follow && port_script_now() >= next_follow;
		long added_size = 0;
		/* a followed file's bytes since the last whole line, read before
		   the lock is taken (the game's reads take it too) */
		char *added = follow_now ? port_script_load(port_script_path, port_script_offset, &added_size, 0) : NULL;
		double wake;
		int ended;
		pthread_mutex_lock(&port_script_lock);
		if (added)
			port_script_take_added(script, added, added_size);
		free(added);
		if (follow_now)
			next_follow = port_script_now() + PORT_SCRIPT_FOLLOW_POLL;
		port_script_taps();
		port_script_make_all_due(script, 0);
		wake = port_script_next_look(script);
		if (port_script_follow && wake > next_follow)
			wake = next_follow;
		ended = !port_script_follow && port_script_first >= script->count && !port_script_any_tap_down();
		pthread_mutex_unlock(&port_script_lock);
		if (ended)
			break;
		port_script_sleep_until(wake);
	}
	fprintf(stderr, "port runtime: gamepad script: %.2f s: the script ended (%d steps); the gamepad stays %s\n",
		port_script_now(), script->count, port_script_pads[PORT_SCRIPT_PORT].plugged ? "plugged in" : "out");
	return NULL;
}

/* the log's line at the start: LINES of the file were read as steps */
static void port_script_say_start(int lines)
{
	char others[16] = "";
	int pad;
	for (pad = 1; pad < PORT_SCRIPT_PADS; pad++)
		if (port_script_running.pads & (1u << pad))
			snprintf(others + strlen(others), sizeof(others) - strlen(others), "%s%d", others[0] ? ", " : "", pad + 1);
	fprintf(stderr, "port runtime: gamepad script: %s: %d lines, %d steps; a gamepad in the first port%s%s%s%s\n",
		port_script_path, lines, port_script_running.count, others[0] ? "; pads " : "", others,
		others[0] ? " at their first steps" : "", port_script_follow ? "; the file is followed" : "");
}

static pthread_once_t port_script_once = PTHREAD_ONCE_INIT;

static void port_script_start_once(void)
{
	pthread_t thread;
	pthread_attr_t attributes;
	int lines;
	const char *follow = port_setting("HALO2_PORT_GAMEPAD_SCRIPT_FOLLOW");
	/* a copy of the file's name: the thread reads the file again by it,
	   and host code may change the environment while the game runs (on
	   Windows that frees the old value) */
	const char *asked = port_setting("HALO2_PORT_GAMEPAD_SCRIPT");
	size_t length = asked ? strlen(asked) + 1 : 0;
	char *copy = length ? (char *)malloc(length) : NULL;
	if (!copy)
	{
		__atomic_store_n(&port_script_started_port, -1, __ATOMIC_RELEASE);
		return;
	}
	memcpy(copy, asked, length);
	port_script_path = copy;
	port_script_start_time = port_monotonic_time();
	port_script_follow = follow && strcmp(follow, "0") != 0;
	pthread_mutex_lock(&port_script_lock);
	/* a followed file's last line without its end of line waits for it */
	lines = port_script_read(port_script_path, &port_script_running, port_script_follow, &port_script_offset,
		&port_script_lines, 0);
	if (lines < 0)
	{
		free(copy);
		port_script_path = NULL;
		__atomic_store_n(&port_script_started_port, -1, __ATOMIC_RELEASE);
		pthread_mutex_unlock(&port_script_lock);
		return;
	}
	__atomic_store_n(&port_script_owned, 1u << PORT_SCRIPT_PORT | port_script_running.pads, __ATOMIC_RELAXED);
	__atomic_store_n(&port_script_started_port, PORT_SCRIPT_PORT, __ATOMIC_RELEASE);
	memset(port_script_pads, 0, sizeof(port_script_pads));
	port_script_pads[PORT_SCRIPT_PORT].plugged = 1;
	port_script_pads[PORT_SCRIPT_PORT].begun = 1;
	port_script_say_start(lines);
	port_script_plug(PORT_SCRIPT_PORT);
	if (port_script_counts_game(&port_script_running))
		port_script_game_look();
	pthread_mutex_unlock(&port_script_lock);
	pthread_attr_init(&attributes);
	pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED);
	if (pthread_create(&thread, &attributes, port_script_thread, NULL) != 0)
		fprintf(stderr, "port runtime: gamepad script: no thread for it; its steps are made only as the game reads its "
			"gamepads%s\n", port_script_follow ? ", and no line added to the file is read" : "");
	pthread_attr_destroy(&attributes);
}

int PORT_HOST_CALL port_gamepad_script_port(void)
{
	const char *path;
	FILE *file;
	int started = __atomic_load_n(&port_script_started_port, __ATOMIC_ACQUIRE);
	if (started != PORT_SCRIPT_NOT_STARTED)
		return started;
	/* before the start: the file tested as the script's read opens it */
	path = port_setting("HALO2_PORT_GAMEPAD_SCRIPT");
	file = path ? fopen(path, "rb") : NULL;
	if (!file)
		return -1;
	fclose(file);
	return PORT_SCRIPT_PORT;
}

unsigned port_gamepad_script_ports(void)
{
	const char *path;
	struct port_script script;
	long used;
	int line;
	unsigned ports;
	int started = __atomic_load_n(&port_script_started_port, __ATOMIC_ACQUIRE);
	if (started != PORT_SCRIPT_NOT_STARTED)
		return started < 0 ? 0 : __atomic_load_n(&port_script_owned, __ATOMIC_ACQUIRE);
	/* before the start: the first port while the file can be opened (as
	   port_gamepad_script_port), and each pad its lines name, read
	   quietly (the start reports the lines it cannot read) */
	path = port_setting("HALO2_PORT_GAMEPAD_SCRIPT");
	if (!path || port_script_read(path, &script, 0, &used, &line, 1) < 0)
		return 0;
	ports = 1u << PORT_SCRIPT_PORT | script.pads;
	free(script.steps);
	return ports;
}

int port_gamepad_script_start(void)
{
	const char *path = port_setting("HALO2_PORT_GAMEPAD_SCRIPT");
	if (!path)
		return 0;
	pthread_once(&port_script_once, port_script_start_once);
	return 1;
}

int PORT_HOST_CALL port_gamepad_script_check(const char *path)
{
	struct port_script script;
	long used;
	int line;
	int lines = port_script_read(path, &script, 0, &used, &line, 0);
	free(script.steps);
	return lines < 0 ? -1 : script.count;
}
