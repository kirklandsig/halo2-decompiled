/* port/runtime/gamepad_script_levels.h: the game's ticks and levels, counted
   for gamepad_script.c alone: a step can be timed on either. */
#ifndef PORT_GAMEPAD_SCRIPT_LEVELS_H
#define PORT_GAMEPAD_SCRIPT_LEVELS_H

#include "gamepad_script_screens.h" /* port_script_long */

/* The game's pointer to its time globals (include/main/globals.h,
   s_game_time_globals), null until the game's start-up has made them. Their
   first byte (active) is set while a level runs, and the long at +8
   (game_time) counts the level's ticks: game_time_globals_initialize sets
   both at a level's start, and game_time_stop clears the byte at its end.

   The pointer has the game's Microsoft name for it and is defined here
   weakly, as null. In the game the game's own definition takes its place; a
   program without its own definition links with this one. The scripted
   gamepad test supplies its own definition.
   It is no weak reference, since GNU ld takes the "@@" in the name for a
   symbol's version and stops at one that nobody defines. A game that GCC
   built has another name for the pointer, so there this one stays null. */
volatile port_game_address port_script_game_time __asm__("?g_game_time_globals@@3PAUs_game_time_globals@@A")
	__attribute__((weak)) = 0;
/* where the script finds each value: offsets in the globals, in bytes */
#define PORT_SCRIPT_GAME_TICK 8 /* game_time (a long) */
#define PORT_SCRIPT_GAME_RATE 2 /* ticks_per_second (a short) */
#define PORT_SCRIPT_GAME_SCALE 12 /* scale, the game's speed (a float) */
/* A level's start: its first second, at the game's own 30 ticks a second. A
   tick count that goes back into these ticks is a level begun again: after an
   opening scene the game restores the state it saved in the level's first
   ticks. In a full run the only such restore takes the count from 6,416
   back to 1. These ticks are allowed on top of port_script_ticks_within.
   Without them, whether a restore to ticks 2 to 4 counts as a new level can
   depend on when the script checks the clock. */
#define PORT_SCRIPT_LEVEL_START_TICKS 30

/* the game's ticks and levels as the script has counted them:
   - port_script_has_looked: the script has looked for them at least once;
   - port_script_in_level: a level ran at the last look;
   - port_script_levels: the levels so far, with one that ran already at the
     first look;
   - port_script_ticks: the ticks since the first look, over all levels;
   - port_script_level_base: the script's tick count at the first sight of
     this level minus the level's own tick then. It can be negative if a
     level already runs at the first look.
   - port_script_level_tick: the level's own tick when last seen. */
static int port_script_has_looked, port_script_in_level, port_script_levels;
static double port_script_ticks, port_script_level_base;
static long port_script_level_tick;
/* when the script last looked at them, in its seconds */
static double port_script_last_look;

/* Estimate the most ticks the game can run in SECONDS of host time.
   Follow game_time_compute_frame_ticks in src/main/game_time.cpp.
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
	PORT_SCRIPT_SET_UP,           /* a level runs, and none did at the last look */
	PORT_SCRIPT_END_NOT_SEEN,     /* a new level, the last one's end not seen */
	PORT_SCRIPT_START_RESTORED    /* a state saved at the level's start restored */
};

/* A level began, seen at its tick TICK: its ticks so far count, but not those
   of a level that ran before the script started. SINCE: the seconds since the
   last look. The caller holds port_script_lock (gamepad_script.c). */
static void port_script_level_begins(enum port_script_beginning how, long tick, double now, double since)
{
	const long before = port_script_level_tick;
	if (port_script_has_looked && tick > 0)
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

/* the game's ticks and levels brought up to NOW. A level begins:
   - when a level runs and none did at the last look;
   - when the last level's end and this one's start both came between two
     looks: the tick count goes back to no more than the game can have run
     since the last look;
   - when the game restores the state it saved at the level's start, as it
     does after an opening scene: the tick count goes back to no more than
     PORT_SCRIPT_LEVEL_START_TICKS above that.
   A tick count that grows adds to the ticks. One that goes back to a later
   place is a checkpoint restored: it adds nothing, and the log says so. The
   caller holds port_script_lock (gamepad_script.c). */
static void port_script_game_look(double now)
{
	const port_game_address address = __atomic_load_n(&port_script_game_time, __ATOMIC_ACQUIRE);
	const unsigned char *globals = PORT_LOAD(const unsigned char *, address);
	const double since = port_script_has_looked ? now - port_script_last_look : 0.0;
	enum port_script_beginning how = PORT_SCRIPT_GOES_ON;
	long tick;
	port_script_last_look = now;
	if (!globals || !__atomic_load_n(globals, __ATOMIC_ACQUIRE))
	{
		port_script_in_level = 0;
		port_script_has_looked = 1;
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
	port_script_has_looked = 1;
}

#endif
