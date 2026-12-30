/* port/checks/host/states.cpp: the game's own state written down, a line for each
   tick, so that two builds of the game can be compared (states.py).

   states.py gives this file to port/link.py in the place of the port's
   start-up, which it includes as it is; nothing here is in the port's own
   program. HALO2_PORT_CHECKS_STATES is the path of the file that the lines
   go to, and with it unset nothing here does anything. The linker puts
   functions of this file in front of the game's.
   states.py reads their names out of this file (the __wrap_ names and those
   given to STATES_OWN_SEED), and states_windows.py does the linker's part
   for a Windows program. They are, by their names in this file:

   - states_frame_time says how long the last frame took. It says one tick,
     whatever the clock says, so that every frame runs one tick and a run
     on a busy machine goes the way of one on a quiet machine;
   - states_options takes a map's options before the map begins. From there to
     the end of the map's first tick the two random seeds are set to the same
     two numbers before every frame: the game's come from the clock, the
     screens shown while a map loads draw from the second as often as they
     are drawn. A game of several players draws its starting places from the
     number the game itself gets by chance, which is set to one number too;
   - states_tick_end stands in front of a function that the game calls near the
     end of each tick (resource_loading_start_requested_waits in
     src/main/game_loop.cpp). After it the line is written;
   - those by which the clock would reach the play all the same: states_input
     reads the gamepads, and states_clock is the clock it asks;
     states_run_ticks runs the ticks of a frame; states_object and
     states_object_after are an object's part of a tick, before the physics and
     after them; states_shots fires a tick's shots; by states_voice_weight and
     states_voice_curves a voice moves its speaker's face and hands; and those
     made by STATES_OWN_SEED draw random numbers from the seed that pictures
     draw from. What each of them holds still is said where it stands below;
   - states_wait waits for the screen between two frames. In a level it does
     not wait: as many ticks a second as the processor makes.

   A line holds the tick, the map's number, the random seed the game draws
   from, and for each table of records in the state how many records are
   taken and a sum of their bytes. Beside the tables: the objects, which lie
   in a heap and not in a table, and their places alone. And the places of
   the cameras that players aim through, which are no part of the state: the
   help with the aim measures from them. A sum is of whole words, in the
   records' order, and says only whether two states are the same.

   The tick is the game's own count. It falls when a level starts, when the
   game goes back to a checkpoint and when an opening ends. Each such beginning counts one
   more 100,000 in the first column, and the seeds are set again there.

   HALO2_PORT_CHECKS_STATES_PLAY=PADS has the first PADS gamepads play in the
   level. A person's press, and a script's, is read a frame earlier or later
   in every run, and from there two runs go their own ways. Here what a
   gamepad holds is worked out from the tick alone (states_play.h), and is
   there before the frame that runs the next tick reads it: every run has
   the same buttons on the same ticks.

   With HALO2_PORT_CHECKS_STATES_LEVEL=TICKS a level of the campaign is won
   once it has run that many ticks, by the function that a level's last
   script calls, and the next one begins: one run goes through the levels,
   and leaves each at the same tick as every other run. After the last one
   the program ends. With HALO2_PORT_CHECKS_STATES_MAP=NUMBER beside it the
   levels before that map's are won after their 30th tick, and it is the last.
   A game of several players is over after as many ticks: the same function
   starts the count of seven seconds that ends one, and the script goes on to
   the next. With HALO2_PORT_CHECKS_STATES_GAMES=COUNT the program ends in the
   last of so many games.

   Most of what a level's scripts do waits for a player in one of the
   level's trigger volumes. HALO2_PORT_CHECKS_STATES_TOUR=TICKS puts the
   first player's unit into the next of them every so many ticks, and says
   so on the standard error.

   HALO2_PORT_CHECKS_STATES_DUMP=KEY writes the whole state once, after the
   tick with that first column, to the file's name with .state appended.
   It holds what the game made of the player's data: states.py reads it,
   says which fields differ, and deletes it.

   Begin at states_tick_end, the last function: it has all that happens
   after a tick, in its order. */

#include "../../link/start.cpp"
#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "camera_modes.h"
#include "game_loop.h"
#include "game_state_cache.h"
#include "input_gamepads.h"
#include "level_catalog.h"
#include "matrix_transform.h"
#include "object_datum.h"
#include "object_kinds.h"
#include "player_datum.h"
#include "projectile_datum.h"
#include "trigger_volumes.h"
#include "unit_object_type.h"
#include "unit_record.h"
#include "vertical_blank_counts.h"
#include "hs_game_evaluators.h"

#include <string.h>

#include "states_play.h"

/* the host's C library and its number of the thread that asks, by the names each system has them under */
#ifdef __ELF__
#define STATES_HOST(linux_name, windows_name) __asm__(linux_name)
#else
#define STATES_HOST(linux_name, windows_name) __asm__(windows_name)
#endif
extern "C" {
char *__cdecl states_setting(const char *name) STATES_HOST("getenv", "_getenv");
int __cdecl states_open(const char *path, int flags, int mode) STATES_HOST("open", "__open");
int __cdecl states_write(int file, const void *data, unsigned int size) STATES_HOST("write", "__write");
int __cdecl states_close(int file) STATES_HOST("close", "__close");
int __cdecl states_format(char *out, unsigned int size, const char *format, ...) STATES_HOST("snprintf", "__snprintf");
int __cdecl states_number(const char *text) STATES_HOST("atoi", "_atoi");
void __cdecl states_exit(int status) STATES_HOST("exit", "_exit");
unsigned long __cdecl states_thread(void) STATES_HOST("pthread_self", "_GetCurrentThreadId@0");
/* port/runtime/host_input.h: a keyboard's place beside a gamepad, which this file takes for its own */
void __cdecl states_pad(int port, unsigned short buttons, const unsigned char analog[8], short left_x, short left_y,
	short right_x, short right_y) STATES_HOST("port_gamepad_beside", "_port_gamepad_beside");
#ifdef PORT_CHECKS_MINIMAL
/* port/checks/undefined.c: whether something was written past a block of memory since the last tick */
void __cdecl states_heap(void) STATES_HOST("port_checks_heap", "_port_checks_heap");
#endif
}

/* write only, made, emptied, and on Windows its bytes as they are: the host's values */
#ifdef __ELF__
enum { STATES_NEW_FILE = 01 | 0100 | 01000 };
#else
enum { STATES_NEW_FILE = 0x1 | 0x100 | 0x200 | 0x8000 };
#endif
/* STATES_POOLS: the most tables that are written. STATES_BEGINNING: what each beginning adds to the first column.
   STATES_PASSED: the ticks of a level that comes before the one HALO2_PORT_CHECKS_STATES_MAP names. STATES_SETTLED: the
   tick of a level from which the tour runs. STATES_STANDARD_ERROR: the number of the standard error's file. */
enum { STATES_POOLS = 96, STATES_BEGINNING = 100000, STATES_PASSED = 30, STATES_SETTLED = 300, STATES_STANDARD_ERROR = 2 };

static int states_file = -2;		/* -2: the setting is not read yet; -1: nothing is written */
static s_record_pool *states_pools[STATES_POOLS];
static long states_pool_count;
static bool states_first_tick;		/* a map has its options and has not run a tick */
static long states_key = -1;		/* the first column of the last line */
static long states_map = -2, states_ticks;	/* the level (-2: none yet), and how many ticks it has run, those that a return to a checkpoint took back too */
static long states_games;		/* the games of several players that have begun */
static bool states_pads_held;		/* the gamepads that play hold what the last tick gave them */
static char states_line[16384];
static int states_used;

/* Two names for each function of the game's that this file stands in front of. The one with states_real_ is the
   game's own,
   which the linker calls __real_ and the game's name. The one without it is defined below and takes the calls that
   come from
   the game's other files. */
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
void __stdcall states_real_object_after(long object_index) __asm__("__real_?object_update_after_physics@@YGXJ@Z");
void __stdcall states_object_after(long object_index) __asm__("__wrap_?object_update_after_physics@@YGXJ@Z");
void states_real_shots(void) __asm__("__real_?weapons_fire_pending_shots@@YIXXZ");
void states_shots(void) __asm__("__wrap_?weapons_fire_pending_shots@@YIXXZ");
real states_real_voice_weight(long tag_index, short set_index, short permutation_index, long sample_index)
	__asm__("__real_?sound_permutation_sample_weight@@YIMJFFJ@Z");
real states_voice_weight(long tag_index, short set_index, short permutation_index, long sample_index)
	__asm__("__wrap_?sound_permutation_sample_weight@@YIMJFFJ@Z");
struct s_sound_animation_curve_set;
void states_real_voice_curves(long object_index, long tag_index, s_sound_animation_curve_set *curves, real time)
	__asm__("__real_?unit_animation_apply_sound_curves@@YIXJJPAUs_sound_animation_curve_set@@M@Z");
void states_voice_curves(long object_index, long tag_index, s_sound_animation_curve_set *curves, real time)
	__asm__("__wrap_?unit_animation_apply_sound_curves@@YIXJJPAUs_sound_animation_curve_set@@M@Z");
void states_real_run_ticks(long count, real *elapsed) __asm__("__real_?game_loop_run_ticks@@YIXJPAM@Z");
void states_run_ticks(long count, real *elapsed) __asm__("__wrap_?game_loop_run_ticks@@YIXJPAM@Z");

void states_real_wait(void) __asm__("__real_?main_time_wait_for_vblank@@YIXXZ");
void states_wait(void) __asm__("__wrap_?main_time_wait_for_vblank@@YIXXZ");
extern __int64 g_main_time_wait_begin_vblank_count, g_main_time_wait_end_vblank_count;
/* src/main/main_frame_timing.cpp, whose third field says that a frame waits for the screen's next blank */
struct s_frame_timing
{
	short frame_interval, requested_interval;
	bool frame_due;
};
extern s_frame_timing g_frame_timing;

static bool states_wanted(void)
{
	if (states_file == -2)
	{
		const char *path = states_setting("HALO2_PORT_CHECKS_STATES");
		states_file = path && *path ? states_open(path, STATES_NEW_FILE, 0600) : -1;
	}
	return states_file >= 0;
}

/* Where the game's state lies in memory. states_size gives its bytes without the last part, 0x40000 bytes that the
   graphics
   device writes. */
static byte *states_memory(void)
{
	return (byte *)g_game_state_cache.memory;
}

static long states_size(void)
{
	return g_game_state_cache.size - 0x40000;
}

static void states_seeds(void)
{
	g_random_seeds->deterministic_seed = 0x12345678;
	g_random_seeds->local_seed = 0x9abcdef0;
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

/* a level of the campaign, or a game of several players: their ticks are written, the menus' are not */
static bool states_in_level(void)
{
	return g_current_game && g_current_game->is_running &&
		(g_current_game->game_mode == _game_mode_campaign_level || g_current_game->game_mode == _game_mode_multiplayer);
}

/* Lets the frames of a level follow each other without a wait for the screen. The two counts are set as after a wait that
   was over at once, and no frame is due. The menus keep the screen's pace, since a script's presses come at their seconds,
   and so do the frames before a map's first tick. */
void states_wait(void)
{
	if (!states_wanted() || !states_in_level() || states_first_tick)
	{
		states_real_wait();
		return;
	}
	g_main_time_wait_begin_vblank_count = g_main_time_wait_end_vblank_count =
		*(__int64 volatile *)&g_vertical_blank_counts.current + 1;
	g_frame_timing.frame_due = false;
}

void states_options(const void *options)
{
	states_real_options(options);
	if (states_wanted())
	{
		g_current_game->game_id_low = 0x2468ace0;
		g_current_game->game_id_high = 0x13579bdf;
		states_seeds();
		states_first_tick = true;
	}
}

/* While a frame's gamepads are read, the clock stands still for the thread that reads them, one tick after the last
   reading. The game counts in the clock's milliseconds how long a button is held, a frame at a time, and a held button does
   its work (another weapon taken, a seat) at a number of them. So here a frame is always as long as a tick. */
enum { STATES_FRAME_MS = 33 };
static bool states_reading;
static unsigned long states_reader;
static dword states_reading_time;

static void states_play(long key);

dword __stdcall states_clock(void)
{
	return states_reading && states_thread() == states_reader ? states_reading_time : states_real_clock();
}

void states_input(void)
{
	if (states_wanted())
	{
		/* (after a level come menus, where only the script presses) */
		if (states_pads_held && !states_in_level())
			states_play(NONE);
		states_reader = states_thread();
		states_reading_time = states_real_clock();
		g_input_globals.update_time = states_reading_time - STATES_FRAME_MS;
		states_reading = true;
	}
	states_real_input();
	states_reading = false;
}

/* Sets the second random seed from the last tick written and the number of the part of a tick that comes next, so that the
   part draws the same numbers in every run. Before the first line is written it does nothing.

   The second seed is meant for what is only seen and heard. Pictures draw from it, as many times as the clock lets
   them, and so do the ticks: for the particles, for which of several like animations a unit plays, and for which of its
   recordings a line of speech is. A line's length is what the actors wait for, so left alone it takes two runs of a
   campaign level apart. It is set from the tick before each tick runs, again for each object before the physics and
   after them, and for the shots: how many draws come before an object's own changes with the number of particles.
   Within
   an object's part the number of earlier draws can change too, so the calls below have a seed of their own. */
static void states_seed(dword part)
{
	if (states_key >= 0 && states_wanted())
		g_random_seeds->local_seed = states_second_seed((unsigned)states_key, part);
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

void __stdcall states_object_after(long object_index)
{
	states_seed((dword)object_index ^ 0x40000000);
	states_real_object_after(object_index);
}

/* the shots of a tick, which leave their weapons together once every object has moved */
void states_shots(void)
{
	states_seed(0x80000000);
	states_real_shots();
}

/* How strongly a speaker's body follows its voice: always 0, so that nobody's face moves. states_voice_curves leaves
   out the
   voice's curves for the same reason. A voice moves its speaker's face and hands by where in it the device is and
   once its
   data is read from the disk, and both are the clock's doing. The head goes with them, and what an actor sees of
   another is
   a line to its head. */
real states_voice_weight(long tag_index, short set_index, short permutation_index, long sample_index)
{
	return states_wanted() ? 0.0f : states_real_voice_weight(tag_index, set_index, permutation_index, sample_index);
}

void states_voice_curves(long object_index, long tag_index, s_sound_animation_curve_set *curves, real time)
{
	if (!states_wanted())
		states_real_voice_curves(object_index, tag_index, curves, time);
}

/* Gives the second seed a value of its own for as long as this object lives, and then puts the old one back. STATES_OWN_SEED
   makes a function in front of one of the game's that holds such an object for the length of the call. Its symbol is the
   game's function by its name for the linker, and its part is the number for states_seed: that of the animation, the unit,
   the player or the sound that the call is about, else 1 for the effects, 2 to 4 for the particles and 5 for the marks on
   the ground. */
struct states_own_seed
{
	dword before;

	states_own_seed(dword part) : before(g_random_seeds->local_seed) { states_seed(part); }
	~states_own_seed()
	{
		if (states_wanted())
			g_random_seeds->local_seed = before;
	}
};
#define STATES_OWN_SEED(result, name, symbol, parameters, arguments, part) \
	result states_real_##name parameters __asm__("__real_" symbol); \
	result states_##name parameters __asm__("__wrap_" symbol); \
	result states_##name parameters \
	{ \
		states_own_seed own(part); \
		return states_real_##name arguments; \
	}

/* which of several like animations a unit or a weapon plays, by its number in the graph; where a shot starts comes from it */
STATES_OWN_SEED(void *, animation, "?animation_graph_choose_variant@@YIPAUc_animation_in_graph@@PAUs_graph_tag@@PAU1@U1@_N@Z",
	(struct s_graph_tag *graph, void *chosen, dword animation, bool first_seed), (graph, chosen, animation, first_seed), animation)
/* when a unit that stands idle moves next */
STATES_OWN_SEED(bool, idle, "?unit_animation_periodic_layer_update@@YI_NJ@Z", (long unit_index), (unit_index), (dword)unit_index)
/* the angle by which a hit turns the view of the player who sees it, and so the aim */
STATES_OWN_SEED(void __stdcall, hit, "?camera_effects_on_damage@@YGXJJPAX0JMM_N@Z",
	(long user, long damage, void *owner, void *direction, long unused, real flash_scale, real feedback_scale, bool directional),
	(user, damage, owner, direction, unused, flash_scale, feedback_scale, directional), (dword)user)
/* where a hit's kick, and a shake that goes on, has moved a player's camera in this frame. The help with the aim measures
   from the camera */
STATES_OWN_SEED(void __stdcall, shake, "?camera_effects_apply_motion@@YGXJPAUtransform4x3f@@@Z",
	(long user, transform4x3f *view), (user, view), (dword)user)
/* which of its recordings a sound is */
STATES_OWN_SEED(void, recording, "?sound_choose_permutation@@YIXJPAUs_sound_permutation_choice@@PA_N@Z",
	(long sound, struct s_sound_permutation_choice *chosen, bool *all_used), (sound, chosen, all_used), (dword)sound)
/* how loud and how high a sound is. It draws only if it can be heard and one of those that play makes room for it, and
   those end by the clock */
STATES_OWN_SEED(long, sound, "?sound_play_with_effect@@YIJPAUs_sound_play_state@@J@Z",
	(struct s_sound_play_state *state, long sound), (state, sound), (dword)sound)
/* A new effect, by each way there is to make one, and the tick of all there are. An effect draws its delays, and which of
   its events it leaves out; damage is an event too. */
STATES_OWN_SEED(void, effects, "?effects_advance_tick@@YIXXZ", (void), (), 1)
STATES_OWN_SEED(long __stdcall, effect_from_parameters, "?effect_new_from_parameters@@YGJPAUs_effect_parameters@@@Z",
	(struct s_effect_parameters *parameters), (parameters), 1)
STATES_OWN_SEED(long, effect_from_impact, "?effect_new_from_impact@@YIJPBTpoint3f@@PBTvector3f@@1JJJ@Z",
	(point3f const *point, vector3f const *direction, vector3f const *normal, long tag, long mode, long deterministic),
	(point, direction, normal, tag, mode, deterministic), 1)
STATES_OWN_SEED(long, effect_at_position, "?effect_start_at_object_position@@YIJJPBUs_effect_owner@@JMMPBTpoint3f@@PBTvector3f@@@Z",
	(long tag, struct s_effect_owner const *owner, long object, real scale_a, real scale_b,
		point3f const *tint_color, vector3f const *direction), (tag, owner, object, scale_a, scale_b, tint_color, direction), 1)
STATES_OWN_SEED(long, effect_attachment, "?effect_new_as_object_attachment@@YIJJJJJF@Z",
	(long object, long tag, long scale_a, long scale_b, short color), (object, tag, scale_a, scale_b, color), 1)
STATES_OWN_SEED(void, effect_at_marker, "?effect_start_at_named_marker@@YIXPBUs_effect_owner@@JJMJFMPBTpoint3f@@PBTvector3f@@@Z",
	(struct s_effect_owner const *owner, long object, long marker_name, real scale_a, long tag, short node, real scale_b,
		point3f const *tint_color, vector3f const *direction),
	(owner, object, marker_name, scale_a, tag, node, scale_b, tint_color, direction), 1)
STATES_OWN_SEED(void, effect_on_node,
	"?effect_new_on_object_node@@YIXPBUs_effect_owner@@MJJFFPAUs_effect_marker@@MPBTpoint3f@@PBTvector3f@@_N@Z",
	(struct s_effect_owner const *owner, real scale_a, long tag, long object, short node, short count,
		struct s_effect_marker *markers, real scale_b, point3f const *tint_color, vector3f const *direction, bool follows),
	(owner, scale_a, tag, object, node, count, markers, scale_b, tint_color, direction, follows), 1)
STATES_OWN_SEED(void, effect_moving,
	"?effect_new_at_markers_with_velocity@@YIXPBUs_effect_owner@@PBTvector3f@@JPAUs_effect_marker@@JJMMPBTpoint3f@@1J@Z",
	(struct s_effect_owner const *owner, vector3f const *velocity, long count, struct s_effect_marker *markers, long tag,
		long marker_name, real scale_a, real scale_b, point3f const *tint_color, vector3f const *direction, long mode),
	(owner, velocity, count, markers, tag, marker_name, scale_a, scale_b, tint_color, direction, mode), 1)
STATES_OWN_SEED(void, effect_at_markers, "?effect_new_at_markers@@YIXPBUs_effect_owner@@JPAUs_effect_marker@@JJ@Z",
	(struct s_effect_owner const *owner, long count, struct s_effect_marker *markers, long mode, long tag),
	(owner, count, markers, mode, tag), 1)
/* The particles that an effect makes and moves on between those draws, and its marks on the ground: there are as many as
   there is room for. */
STATES_OWN_SEED(long, particles_new, "?particle_system_create@@YIJPAUs_effect_particle_system_definition@@JJFJ@Z",
	(struct s_effect_particle_system_definition *definition, long effect, long tag, short index, long event),
	(definition, effect, tag, index, event), 2)
STATES_OWN_SEED(void, particles_emitted,
	"?particle_system_emit_at_transform@@YIXPAUs_particle_system_datum@@PAUs_particle_system_spawn@@PBUtransform4x3f@@_N@Z",
	(struct s_particle_system_datum *system, struct s_particle_system_spawn *spawn, transform4x3f const *place,
		bool for_first_person), (system, spawn, place, for_first_person), 3)
STATES_OWN_SEED(void __stdcall, particles_tick, "?particle_systems_advance_roots@@YGXM@Z", (real dt), (dt), 4)
STATES_OWN_SEED(void, decal, "?decal_place_at_point@@YIXPBTpoint3f@@PAUs_effect_source@@JPBTvector3f@@M_NJJ@Z",
	(point3f const *point, struct s_effect_source *source, long tag, vector3f const *trace_vector, real radius_scale,
		bool deterministic, long sequence_index, long quad_points),
	(point, source, tag, trace_vector, radius_scale, deterministic, sequence_index, quad_points), 5)

static dword states_sum(dword sum, const void *data, long size)
{
	const dword *words = (const dword *)data;
	for (long i = 0; i < size / 4; i++)
		sum = (sum ^ words[i]) * 16777619u + (sum >> 15);
	return sum;
}

/* Adds the object's bytes from *at up to a piece that is left out, and moves *at past that piece. Returns the new sum. A
   piece with no size is not there: the sum and *at stay as they are. The pieces must be given in the order they lie in. */
static dword states_sum_to(dword sum, const byte *object, long *at, long offset, long size)
{
	if (size <= 0)
		return sum;
	sum = states_sum(sum, object + *at, offset - *at);
	*at = offset + size;
	return sum;
}

/* Adds an object's memory to the sum, but for what is only seen and heard: its row in the cache of light
   (lighting_cache_index), which it
   gets when a picture first shows it; the numbers of the lights, sounds and effects on it; its bones and the list of those
   it blends from (root_node in the header), some of which the game works out only for a picture
   (object_nodes_complete_for_rendering); and what a biped or a vehicle says, with the sound that plays. And but for two
   words that hold what the stack held: the one of a projectile's target.marker_index, whose upper half nobody sets, and a
   biped's ground_bsp_key, which is set and read only where the biped stands on an object. */
static dword states_sum_object(dword sum, const s_object_header_datum *header)
{
	const byte *object = (const byte *)header->object;
	const s_object_common_datum *common = header->object;
	long size = *(const word *)&header->size, at = 0;
	sum = states_sum_to(sum, object, &at, offsetof(s_object_common_datum, lighting_cache_index), 4);
	if (header->type == _object_kind_projectile)
		sum = states_sum_to(sum, object, &at, offsetof(s_projectile, target.marker_index), 4);
	if (header->type == _object_kind_biped)
		sum = states_sum_to(sum, object, &at, offsetof(s_biped_record, ground_bsp_key), 4);
	sum = states_sum_to(sum, object, &at, common->attachments_offset, common->attachments_size);
	sum = states_sum_to(sum, object, &at, common->node_matrices_offset, common->node_matrices_size);
	sum = states_sum_to(sum, object, &at, common->orientations_offset, common->orientations_size);
	sum = states_sum_to(sum, object, &at, common->previous_orientations_offset, common->previous_orientations_size);
	if (header->type == _object_kind_biped || header->type == _object_kind_vehicle)
	{
		const s_unit_record *unit = (const s_unit_record *)object;
		sum = states_sum_to(sum, object, &at, unit->dialogue_offset, unit->dialogue_size);
	}
	return states_sum(sum, object + at, size - at);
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

/* Finds the tables of the state by the mark each has in its head, and writes the first line, which has their names.
   (The search goes over free
   records too, which a checked program has closed.) */
__attribute__((no_sanitize("address"))) static void states_find_pools(void)
{
	states_put("tick\tmap\tseed\tobjects\tplaces\tcameras");
	for (long at = 0; at + (long)sizeof(s_record_pool) <= states_size() && states_pool_count < STATES_POOLS; at += 4)
	{
		s_record_pool *pool = (s_record_pool *)(states_memory() + at);
		if (pool->signature != DATA_ARRAY_SIGNATURE || !pool->data || pool->size <= 0 || pool->size > 0x10000 ||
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
	states_write(file, states_memory(), states_size());
	states_close(file);
}

/* a setting that is a number (0: not set) */
static long states_number_of(const char *name)
{
	const char *text = states_setting(name);
	return text ? states_number(text) : 0;
}

/* Gives each gamepad that plays what it holds in the tick after this one. The key is the first column of this tick's line,
   from which states_hold works it out. With the key NONE each of them lets everything go. */
static void states_play(long key)
{
	static long pads = -1;
	static const struct states_held nothing = {0, {0, 0, 0, 0, 0, 0, 0, 0}, 0, 0, 0, 0};
	if (pads < 0)
		pads = states_number_of("HALO2_PORT_CHECKS_STATES_PLAY");
	for (int port = 0; port < pads && port < 4; port++)
	{
		struct states_held held = key == NONE ? nothing : states_hold((unsigned)key, (unsigned)port);
		states_pad(port, held.buttons, held.analog, held.left_x, held.left_y, held.right_x, held.right_y);
	}
	states_pads_held = key != NONE;
}

/* how many ticks the level that runs, or the game of several players, is given (0: no end), and whether it is the last one */
static long states_length(bool *last)
{
	static long length = -1, only, games;
	if (length < 0)
	{
		length = states_number_of("HALO2_PORT_CHECKS_STATES_LEVEL");
		only = states_number_of("HALO2_PORT_CHECKS_STATES_MAP");
		games = states_number_of("HALO2_PORT_CHECKS_STATES_GAMES");
	}
	if (g_current_game->game_mode == _game_mode_multiplayer)
	{
		*last = states_games == games;
		return length;
	}
	*last = only ? g_current_game->map_id == only :
		level_next_campaign_map(g_current_game->campaign_id, g_current_game->map_id) == NONE;
	return only && !*last ? STATES_PASSED : length;
}

/* Brings states_map, states_ticks and states_games up to this tick and returns the first column of its line. A tick
   with a
   lower number than the last one begins something: a level, a game, or the way on from a checkpoint. The seeds are set
   again there. */
static long states_new_key(void)
{
	static long last = -1, beginnings = -1;
	long tick = g_game_time_globals->game_time;
	bool begins = beginnings < 0 || tick < last, several = g_current_game->game_mode == _game_mode_multiplayer;
	if (begins)
	{
		beginnings++;
		states_seeds();
		states_games += several;
	}
	last = tick;
	/* (a level's ticks continue after a checkpoint, so its map's number tells it from the next; a game of several players
	   has no checkpoints, and the next may be on the same map) */
	bool goes_on = g_current_game->map_id == states_map && !(several && begins);
	states_ticks = goes_on ? states_ticks + 1 : 1;
	states_map = g_current_game->map_id;
	return beginnings * STATES_BEGINNING + tick;
}

/* the line's first columns: the tick, the map, the random seed, the objects and their places, and those of the players' cameras */
static void states_put_objects(void)
{
	char text[96];
	dword objects = 0, places = 0, cameras = 0;
	long count = 0;
	for (long i = 0; i < g_object_headers->high_water_index; i++)
	{
		const s_object_header_datum *header = (const s_object_header_datum *)(g_object_headers->data + i * g_object_headers->size);
		if (!header->identifier || !header->object)
			continue;
		count++;
		places = states_sum(places, &header->object->position, sizeof(point3f));
		objects = states_sum_object(objects, header);
	}
	/* (a player aims in the first person and from behind; a scene's camera and that of a player who is down are only seen,
	   and in the tick that gives the player a unit the camera still stands where they left it) */
	static bool aimed[4];
	for (long i = 0; i < 4; i++)
	{
		bool aims = camera_get_view_type(i) <= _camera_view_following;
		if (aims && aimed[i])
			cameras = states_sum(cameras, &g_camera_observer_cameras[i].view.position, sizeof(point3f));
		aimed[i] = aims;
	}
	states_format(text, sizeof(text), "%ld\t%ld\t%lx\t%ld:%lx\t%lx\t%lx", states_key, states_map,
		(unsigned long)g_random_seeds->deterministic_seed, count, (unsigned long)objects, (unsigned long)places, (unsigned long)cameras);
	states_put(text);
}

/* a column for each table of the state: its records and a sum of their bytes */
static void states_put_tables(void)
{
	char text[96];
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
}

/* Moves a unit into the middle of a trigger volume and returns true. The first height tried is 0.5 above the volume's
   floor,
   or the middle of a volume less than 1 high. Where that has no room, other heights follow. Returns false when the unit
   stays where it is. */
static bool states_put_into_volume(long unit_index, long volume_index)
{
	const vector3f *size = &g_scenario->trigger_volume_entries[volume_index].extents;
	const real heights[] = {size->k < 1.0f ? size->k * 0.5f : 0.5f, size->k * 0.5f, size->k * 0.2f, size->k * 0.8f, size->k * 0.05f};
	transform4x3f volume;
	if (!trigger_volume_get_matrix(volume_index, &volume))
		return false;
	for (long i = 0; i < NUMBEROF(heights); i++)
	{
		point3f inside = {size->i * 0.5f, size->j * 0.5f, heights[i]}, place;
		matrix_transform_point(&volume, &inside, &place);
		if (object_move_to_clear_spot(object_get_root(unit_index), NONE, &place, NULL, 0.0f, 1.0f, false))
			return true;
	}
	return false;
}

/* The tour of a level's trigger volumes, once its opening has put the players where it wants them. A volume may have no room
   for the unit, or lie in a part of the level that is not loaded yet, so the tour goes round until the level is over. */
static void states_tour(void)
{
	enum { AT_ONCE = 12 };	/* volumes tried in one tick: a search for room takes its time */
	static long every = -1, next;
	if (every < 0)
		every = states_number_of("HALO2_PORT_CHECKS_STATES_TOUR");
	if (states_ticks == 1)
		next = 0;
	if (!every || states_ticks < STATES_SETTLED || states_ticks % every)
		return;
	const s_player_datum *player = PLAYER_DATUM_AT(0);
	long count = *(const long *)g_scenario->trigger_volume_count;
	if (!player->identifier || player->unit_index == NONE)
		return;
	for (long i = 0; i < AT_ONCE && i < count; i++)
	{
		long volume = next++ % count;
		if (states_put_into_volume(player->unit_index, volume))
		{
			char text[96];
			int size = states_format(text, sizeof(text), "states: map %ld, tick %ld: in trigger volume %ld of %ld\n", states_map,
				states_ticks, volume, count);
			states_write(STATES_STANDARD_ERROR, text, size);
			return;
		}
	}
}

/* Ends a level that has run its ticks. After the last level it ends the program. */
static void states_end_level(void)
{
	bool is_last;
	if (states_ticks != states_length(&is_last))
		return;
	if (is_last)
		states_exit(0);
	game_finish();
}

void states_tick_end(void)
{
	states_real_tick_end();
	if (!states_wanted() || !states_memory() || !states_in_level())
		return;
	if (!states_pool_count)
		states_find_pools();
	states_first_tick = false;
	states_key = states_new_key();
	states_put_objects();
	states_put_tables();
	states_line_end();
	states_dump(states_key);
	states_play(states_key);
	states_tour();
#ifdef PORT_CHECKS_MINIMAL
	states_heap();
#endif
	states_end_level();
}
