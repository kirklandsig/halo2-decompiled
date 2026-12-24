/* port/checks/host/states.cpp: the game's own state written down, a line for each
   tick, so that two builds of the game can be compared (states.py).

   states.py gives this file to port/link.py in the place of the port's
   start-up, which it includes as it is; nothing here is in the port's own
   program, and with HALO2_PORT_CHECKS_STATES unset nothing here does
   anything. The linker puts these functions of this file in front of the
   game's (states.py has their names):

   - the one that takes the memory of the game's state, for its address;
   - the one that says how long the last frame took. It says one tick,
     whatever the clock says, so that every frame runs one tick and a run
     on a busy machine goes the way of one on a quiet machine;
   - the one that takes a map's options before the map begins. From there to
     the end of the map's first tick the two random seeds are set to the same
     two numbers before every frame: the game's come from the clock, the
     screens shown while a map loads draw from the second as often as they
     are drawn. A game of several players draws its starting places from the
     number the game itself gets by chance, which is set to one number too;
   - the one that ends a tick. After it the line is written.
   - three by which the clock would reach the play all the same: the one that
     reads the gamepads, with the clock it asks; the one that begins an
     object's part of a tick; and the one that chooses which of its recordings
     a sound is. What each of them holds still is said where it stands below.

   A line holds the tick, the random seed the game draws from, and for each
   table of records in the state how many records are taken and a sum of
   their bytes. Beside the tables: the objects' places alone, and the first
   0x130 bytes of every object, which lie in a heap and not in a table. A
   sum is of whole words, in the records' order, and says only whether two
   states are the same.

   A level's ticks begin again from 1 when a level starts, when it goes back
   to a checkpoint and when an opening ends. Each such beginning counts one
   more 100,000 in the first column, and the seeds are set again there.

   HALO2_PORT_CHECKS_STATES_PLAY=PADS has the first PADS gamepads play in the
   level. A person's press, and a script's, is read a frame earlier or later
   in every run, and from there two runs go their own ways. Here what a
   gamepad holds is worked out from the tick alone (states_play.h), and is
   there before the frame that runs the next tick reads it: every run has
   the same buttons on the same ticks.

   HALO2_PORT_CHECKS_STATES_DUMP=KEY writes the whole state once, after the
   tick with that first column, to the file's name with .state behind it.
   It holds what the game made of the player's data: states.py reads it,
   says which fields differ, and deletes it. */

#include "../../link/start.cpp"
#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "input_gamepads.h"

#include <string.h>

#include "states_play.h"

extern "C" {
char *__cdecl states_setting(const char *name) __asm__("getenv");
int __cdecl states_open(const char *path, int flags, int mode) __asm__("open");
int __cdecl states_write(int file, const void *data, unsigned int size) __asm__("write");
int __cdecl states_close(int file) __asm__("close");
int __cdecl states_format(char *out, unsigned int size, const char *format, ...) __asm__("snprintf");
int __cdecl states_number(const char *text) __asm__("atoi");
unsigned long __cdecl states_thread(void) __asm__("pthread_self");
/* port/runtime/host_input.h: a keyboard's place beside a gamepad, which this file takes for its own */
void __cdecl states_pad(int port, unsigned short buttons, const unsigned char analog[8], short left_x, short left_y,
	short right_x, short right_y) __asm__("port_gamepad_beside");
}

/* write only, made, emptied: the host's values */
enum { STATES_NEW_FILE = 01 | 0100 | 01000 };
enum { STATES_POOLS = 96, STATES_BEGINNING = 100000, STATES_OBJECT = 0x130, STATES_PLACE = 0x64 };

static byte *states_memory;
static long states_size;
static int states_file = -2;		/* -2: the setting is not read yet; -1: nothing is written */
static s_record_pool *states_pools[STATES_POOLS];
static long states_pool_count;
static bool states_first_tick;		/* a map has its options and has not run a tick */
static long states_key = -1;		/* the first column of the last line */
static char states_line[16384];
static int states_used;

void *states_real_take(long size, long fast_size) __asm__("__real_?game_state_cache_allocate@@YIPAXJJ@Z");
void *states_take(long size, long fast_size) __asm__("__wrap_?game_state_cache_allocate@@YIPAXJJ@Z");
real states_real_frame_time(void) __asm__("__real_?main_time_advance_frame@@YIMXZ");
real states_frame_time(void) __asm__("__wrap_?main_time_advance_frame@@YIMXZ");
void states_real_options(const void *options) __asm__("__real_?game_options_apply@@YIXPBUs_game_options@@@Z");
void states_options(const void *options) __asm__("__wrap_?game_options_apply@@YIXPBUs_game_options@@@Z");
void states_real_tick_end(void) __asm__("__real_?resource_loading_start_requested_waits@@YIXXZ");
void states_tick_end(void) __asm__("__wrap_?resource_loading_start_requested_waits@@YIXXZ");
void states_real_input(void) __asm__("__real_?input_update_all@@YIXXZ");
void states_input(void) __asm__("__wrap_?input_update_all@@YIXXZ");
dword __stdcall states_real_clock(void) __asm__("__real__GetTickCount@0");
dword __stdcall states_clock(void) __asm__("__wrap__GetTickCount@0");
bool __stdcall states_real_object(long object_index) __asm__("__real_?object_tick_before_physics@@YG_NJ@Z");
bool __stdcall states_object(long object_index) __asm__("__wrap_?object_tick_before_physics@@YG_NJ@Z");
struct s_sound_permutation_reference;
void states_real_recording(long sound, s_sound_permutation_reference *chosen, bool *all_used) __asm__("__real_?sound_choose_permutation@@YIXJPAUs_sound_permutation_reference@@PA_N@Z");
void states_recording(long sound, s_sound_permutation_reference *chosen, bool *all_used) __asm__("__wrap_?sound_choose_permutation@@YIXJPAUs_sound_permutation_reference@@PA_N@Z");
void states_real_run_ticks(long count, real *elapsed) __asm__("__real_?game_loop_run_ticks@@YIXJPAM@Z");
void states_run_ticks(long count, real *elapsed) __asm__("__wrap_?game_loop_run_ticks@@YIXJPAM@Z");

static bool states_wanted(void)
{
	if (states_file == -2)
	{
		const char *path = states_setting("HALO2_PORT_CHECKS_STATES");
		states_file = path && *path ? states_open(path, STATES_NEW_FILE, 0600) : -1;
	}
	return states_file >= 0;
}

void *states_take(long size, long fast_size)
{
	void *memory = states_real_take(size, fast_size);
	if (!states_memory)
	{
		states_memory = (byte *)memory;
		states_size = size > fast_size ? size : fast_size;
	}
	return memory;
}

static void states_seeds(void)
{
	g_random_seeds->deterministic_seed = 0x12345678;
	g_random_seeds->seed = 0x9abcdef0;
}

real states_frame_time(void)
{
	real time = states_real_frame_time();
	if (!states_wanted())
		return time;
	if (states_first_tick)
		states_seeds();
	return 1.0f / 30.0f;
}

void states_options(const void *options)
{
	states_real_options(options);
	if (states_wanted())
	{
		g_current_game_options->id_a = 0x2468ace0;
		g_current_game_options->id_b = 0x13579bdf;
		states_seeds();
		states_first_tick = true;
	}
}

/* How long a button is held the game counts in the clock's milliseconds, a frame at a time, and a held button does its
   work (another weapon taken, a seat) at a number of them. Here a frame is always as long as a tick: while the frame's
   gamepads are read, its clock stands still for the thread that reads them, one tick after the last reading. */
enum { STATES_FRAME_MS = 33 };
static bool states_reading;
static unsigned long states_reader;
static dword states_reading_time;

dword __stdcall states_clock(void)
{
	return states_reading && states_thread() == states_reader ? states_reading_time : states_real_clock();
}

void states_input(void)
{
	if (states_wanted())
	{
		states_reader = states_thread();
		states_reading_time = states_real_clock();
		g_input_globals.update_time = states_reading_time - STATES_FRAME_MS;
		states_reading = true;
	}
	states_real_input();
	states_reading = false;
}

/* The second seed is meant for what is only seen and heard. Pictures draw from it, as many times as the clock lets
   them, and so do the ticks: for the particles, for which of several like animations a unit plays, and for which of its
   recordings a line of speech is. A line's length is what the actors wait for, so left alone it takes two runs of a
   campaign level apart. It is set from the tick before each tick runs; again for each object, since the draws before
   an object's own are as many as there are particles; and for the choice of a recording, which leaves it as it was. */
static bool states_seed(dword part)
{
	if (states_key < 0 || !states_wanted())
		return false;
	g_random_seeds->seed = states_second_seed((unsigned)states_key, part);
	return true;
}

void states_run_ticks(long count, real *elapsed)
{
	states_seed(0);
	states_real_run_ticks(count, elapsed);
}

bool __stdcall states_object(long object_index)
{
	states_seed((dword)object_index);
	return states_real_object(object_index);
}

void states_recording(long sound, s_sound_permutation_reference *chosen, bool *all_used)
{
	dword before = g_random_seeds->seed;
	bool set = states_seed((dword)sound);
	states_real_recording(sound, chosen, all_used);
	if (set)
		g_random_seeds->seed = before;
}

static dword states_sum(dword sum, const void *data, long size)
{
	const dword *words = (const dword *)data;
	for (long i = 0; i < size / 4; i++)
		sum = (sum ^ words[i]) * 16777619u + (sum >> 15);
	return sum;
}

static void states_put(const char *text)
{
	int size = (int)strlen(text);
	if (states_used + size < (int)sizeof(states_line))
	{
		memcpy(states_line + states_used, text, size);
		states_used += size;
	}
}

static void states_line_end(void)
{
	states_put("\n");
	states_write(states_file, states_line, states_used);
	states_used = 0;
}

/* the tables of the state, by the mark each has in its head, and the first line: their names */
static void states_find_pools(void)
{
	states_put("tick\tseed\tobjects\tplaces");
	for (long at = 0; at + (long)sizeof(s_record_pool) <= states_size && states_pool_count < STATES_POOLS; at += 4)
	{
		s_record_pool *pool = (s_record_pool *)(states_memory + at);
		if (pool->signature != 0x64407440 || !pool->data || pool->size <= 0 || pool->size > 0x10000 ||
			pool->maximum_count > 0x2000)
			continue;
		states_pools[states_pool_count++] = pool;
		char name[0x22];
		name[0] = '\t';
		int n = 0;
		for (; n < 0x20 && pool->name[n]; n++)
			name[n + 1] = pool->name[n] == ' ' ? '_' : pool->name[n];
		name[n + 1] = 0;
		states_put(name);
	}
	states_line_end();
}

static void states_dump(long key)
{
	const char *want = states_setting("HALO2_PORT_CHECKS_STATES_DUMP");
	if (!want || !*want || states_number(want) != key)
		return;
	char path[1024];
	states_format(path, sizeof(path), "%s.state", states_setting("HALO2_PORT_CHECKS_STATES"));
	int file = states_open(path, STATES_NEW_FILE, 0600);
	states_write(file, states_memory, states_size);
	states_close(file);
}

/* the gamepads that play: what each holds in the tick after this one */
static void states_play(long key)
{
	static long pads = -1;
	if (pads < 0)
	{
		const char *text = states_setting("HALO2_PORT_CHECKS_STATES_PLAY");
		pads = text ? states_number(text) : 0;
	}
	for (int port = 0; port < pads && port < 4; port++)
	{
		struct states_held held = states_hold((unsigned)key, (unsigned)port);
		states_pad(port, held.buttons, held.analog, held.left_x, held.left_y, held.right_x, held.right_y);
	}
}

void states_tick_end(void)
{
	static long last = -1, beginnings = -1;
	states_real_tick_end();
	/* a level's own ticks only: 1 is the campaign and 2 a game of several players, 3 the menus */
	if (!states_wanted() || !states_memory || !g_current_game_options || !g_current_game_options->is_running ||
		(g_current_game_options->state != 1 && g_current_game_options->state != 2))
		return;
	long tick = g_game_time_globals->game_time;
	if (beginnings < 0)
		states_find_pools();
	if (beginnings < 0 || tick < last)
	{
		beginnings++;
		states_seeds();
	}
	last = tick;
	states_first_tick = false;

	char text[96];
	dword objects = 0, places = 0;
	long count = 0;
	for (long i = 0; i < g_object_headers->high_water_index; i++)
	{
		byte *header = g_object_headers->data + i * g_object_headers->size;
		byte *object = *(word *)header ? *(byte **)(header + 8) : NULL;
		if (!object)
			continue;
		count++;
		places = states_sum(places, object + STATES_PLACE, sizeof(point3f));
		objects = states_sum(objects, object, STATES_OBJECT);
	}
	long key = states_key = beginnings * STATES_BEGINNING + tick;
	states_format(text, sizeof(text), "%ld\t%lx\t%ld:%lx\t%lx", key, (unsigned long)g_random_seeds->deterministic_seed, count,
		(unsigned long)objects, (unsigned long)places);
	states_put(text);
	for (long k = 0; k < states_pool_count; k++)
	{
		s_record_pool *pool = states_pools[k];
		dword sum = 0;
		long taken = 0;
		for (long i = 0; pool->valid && i < pool->high_water_index; i++)
		{
			const byte *record = pool->data + i * pool->size;
			if (*(const short *)record)
			{
				taken++;
				sum = states_sum(sum, record, pool->size);
			}
		}
		states_format(text, sizeof(text), "\t%ld:%lx", taken, (unsigned long)sum);
		states_put(text);
	}
	states_line_end();
	states_dump(key);
	states_play(key);
}
