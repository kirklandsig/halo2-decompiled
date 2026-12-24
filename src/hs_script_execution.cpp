// @flags /O2 /arch:SSE /Gr
/* The script interpreter runs scenario scripts and individual expressions. Each thread
   saves unfinished calls on its stack so the interpreter can resume after a wait.
   External globals give scripts access to values in the engine. */

#include "base_definitions.h"
#include "globals.h"
#include "slot_handler.h"
#include "data_array.h"
#include "hs.h"
#include <stddef.h>
#include <string.h>

/* Each frame holds the expression in progress and its local values. A caller sets result
   in its own frame before pushing the frame for a nested call. */
struct s_hs_frame
{
	s_hs_frame *next;
	long expression_index;
	long *result;
	short size;
	byte local_values[2];
};

/* The base frame and the space for nested calls share a thread's 0x418-byte record. */
struct s_hs_thread
{
	short salt;
	byte type;
	byte flags;
	long script_index;
	long sleep_until;
	byte saved_wake_time[4];
	s_hs_frame *frame;
	long result;
	s_hs_frame stack;
	byte unknown28[0x418 - 0x28];
};

/* In a 20-byte call node, value points to the name node by index. The link at byte 8
   leads from the name to the first argument and from each argument to the next. */
struct s_hs_expression
{
	short salt;
	short value_type;
	short type;
	byte flags;
	byte unknown07[0x10 - 0x7];
	long value;
};

/* Each global occupies eight bytes in g_hs_global_values, regardless of its script type. */
struct s_hs_global_value
{
	byte unknown0[4];
	script_value value;
};

/* If the address is null, reads return the type's default and writes have no effect on the engine. */
struct s_hs_external_global
{
	short type;
	byte unknown2[2];
	void *address;
};

/* The scenario stores scripts and globals in separate arrays of 0x28-byte records. */
struct s_hs_script
{
	byte unknown00[0x20];
	short type;
	short return_type;
	long root_expression_index;
};

struct s_hs_global
{
	byte unknown00[0x20];
	short type;
	byte unknown22[0x28 - 0x22];
};

struct s_hs_scenario_view
{
	byte unknown000[0x1bc];
	s_hs_script *scripts;
	byte unknown1c0[4];
	s_hs_global *globals;
};

typedef long (__stdcall *t_hs_cast_proc)(long value);

extern s_record_pool *g_hs_threads;
extern s_record_pool *g_hs_expression_nodes;
extern t_hs_cast_proc g_hs_type_cast_table[0x3e * 0x3e];
extern s_record_pool *g_hs_global_values;
extern real g_render_viewport_scale;
extern bool g_object_lighting_blend_enabled;
extern real g_object_lighting_steepness_limit;
extern real g_object_lighting_fill_turn_degrees;
extern real g_sound_driver_reverb_gain;
extern bool g_decal_placement_enabled;
extern bool g_breakable_surface_effects_enabled;
extern real g_camera_first_person_fov_scale;
extern long g_ai_script_context_actor;
extern long g_ai_script_context_squad;
extern bool g_effect_dead_biped_parts_enabled;
extern bool g_motion_sensor_shows_all_objects;

extern bool g_467474 = true;
extern bool g_468ca8 = true;
extern real g_467444 = 0.03f;
extern real g_46744c = 0.8f;
extern real g_467450 = 2.0f;
extern real g_467454 = 0.5f;
extern real g_467458 = 0.05f;
extern real g_46745c = 0.95f;
extern real g_467460 = 0.5f;
extern real g_467478 = 0.4f;
extern real g_46747c = 0.8f;
extern real g_467480 = 0.8f;
extern real g_467488 = 30.0f;
extern real g_46748c = 15.0f;
extern real g_467490 = 80.0f;
extern short g_hs_integer_sequence_storage[17] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 0, 1, 2, 3, 4, 5, 6 };
bool g_4e6385;
bool g_510c38;
bool g_510c61;
bool g_510c8c;
bool g_51ecb8;

extern s_hs_external_global g_hs_external_global_definitions_table[1053] =
{
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, &g_510c38 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 6, {0, 0}, &g_camera_first_person_fov_scale }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 7, {0, 0}, 0 }, { 7, {0, 0}, 0 },
	{ 7, {0, 0}, 0 }, { 7, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 7, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 7, {0, 0}, 0 },
	{ 7, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 7, {0, 0}, 0 }, { 7, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 7, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 7, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 6, {0, 0}, 0 },
	{ 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 },
	{ 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 },
	{ 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 7, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 },
	{ 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 },
	{ 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 6, {0, 0}, 0 },
	{ 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 },
	{ 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 6, {0, 0}, 0 },
	{ 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 8, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 6, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 7, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 6, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 },
	{ 6, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 6, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 7, {0, 0}, 0 }, { 7, {0, 0}, 0 }, { 7, {0, 0}, 0 },
	{ 7, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 6, {0, 0}, 0 },
	{ 7, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 7, {0, 0}, 0 }, { 7, {0, 0}, 0 },
	{ 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 7, {0, 0}, 0 }, { 7, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 },
	{ 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 },
	{ 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 6, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 5, {0, 0}, &g_effect_dead_biped_parts_enabled }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 6, {0, 0}, &g_sound_driver_reverb_gain }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, &g_4e6385 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, &g_510c8c }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 6, {0, 0}, &g_467444 },
	{ 6, {0, 0}, &g_46744c }, { 6, {0, 0}, &g_467450 }, { 6, {0, 0}, &g_467454 }, { 5, {0, 0}, &g_object_lighting_blend_enabled }, { 6, {0, 0}, &g_467458 }, { 6, {0, 0}, &g_46745c }, { 6, {0, 0}, &g_467460 }, { 5, {0, 0}, &g_467474 },
	{ 6, {0, 0}, &g_467478 }, { 6, {0, 0}, &g_46747c }, { 6, {0, 0}, &g_467480 }, { 6, {0, 0}, &g_object_lighting_steepness_limit }, { 6, {0, 0}, &g_467488 }, { 6, {0, 0}, &g_46748c }, { 6, {0, 0}, &g_467490 }, { 6, {0, 0}, &g_object_lighting_fill_turn_degrees },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 8, {0, 0}, 0 },
	{ 8, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 6, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 6, {0, 0}, &g_render_viewport_scale }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 8, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 8, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 50, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, &g_motion_sensor_shows_all_objects }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 },
	{ 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 8, {0, 0}, 0 },
	{ 8, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, &g_breakable_surface_effects_enabled }, { 5, {0, 0}, &g_decal_placement_enabled },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 8, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 7, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 7, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 8, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 19, {0, 0}, &g_ai_script_context_squad }, { 19, {0, 0}, &g_ai_script_context_actor }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 7, {0, 0}, &g_hs_integer_sequence_storage[0] }, { 7, {0, 0}, &g_hs_integer_sequence_storage[1] }, { 7, {0, 0}, &g_hs_integer_sequence_storage[2] },
	{ 7, {0, 0}, &g_hs_integer_sequence_storage[3] }, { 7, {0, 0}, &g_hs_integer_sequence_storage[4] }, { 7, {0, 0}, &g_hs_integer_sequence_storage[5] }, { 7, {0, 0}, &g_hs_integer_sequence_storage[6] }, { 7, {0, 0}, &g_hs_integer_sequence_storage[7] }, { 7, {0, 0}, &g_hs_integer_sequence_storage[8] }, { 7, {0, 0}, &g_hs_integer_sequence_storage[9] }, { 7, {0, 0}, &g_hs_integer_sequence_storage[10] },
	{ 7, {0, 0}, &g_hs_integer_sequence_storage[11] }, { 7, {0, 0}, &g_hs_integer_sequence_storage[12] }, { 7, {0, 0}, &g_hs_integer_sequence_storage[13] }, { 7, {0, 0}, &g_hs_integer_sequence_storage[14] }, { 7, {0, 0}, &g_hs_integer_sequence_storage[15] }, { 7, {0, 0}, &g_hs_integer_sequence_storage[16] }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 8, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 8, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 49, {0, 0}, 0 }, { 49, {0, 0}, 0 }, { 49, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 8, {0, 0}, 0 },
	{ 8, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 8, {0, 0}, 0 },
	{ 8, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 8, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 8, {0, 0}, 0 },
	{ 5, {0, 0}, &g_510c61 }, { 5, {0, 0}, 0 }, { 7, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 5, {0, 0}, &g_51ecb8 }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 },
	{ 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 6, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 8, {0, 0}, 0 }, { 5, {0, 0}, 0 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, &g_468ca8 },
	{ 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }, { 5, {0, 0}, 0 }
};

/* Bit 15 marks an external global. The remaining 15 bits select its definition here. */
s_hs_external_global *g_hs_builtin_global_lookup_table[1053] =
{
	&g_hs_external_global_definitions_table[0], &g_hs_external_global_definitions_table[1], &g_hs_external_global_definitions_table[2], &g_hs_external_global_definitions_table[3], &g_hs_external_global_definitions_table[4], &g_hs_external_global_definitions_table[5], &g_hs_external_global_definitions_table[6], &g_hs_external_global_definitions_table[7],
	&g_hs_external_global_definitions_table[8], &g_hs_external_global_definitions_table[9], &g_hs_external_global_definitions_table[10], &g_hs_external_global_definitions_table[11], &g_hs_external_global_definitions_table[12], &g_hs_external_global_definitions_table[13], &g_hs_external_global_definitions_table[14], &g_hs_external_global_definitions_table[15],
	&g_hs_external_global_definitions_table[16], &g_hs_external_global_definitions_table[17], &g_hs_external_global_definitions_table[18], &g_hs_external_global_definitions_table[19], &g_hs_external_global_definitions_table[20], &g_hs_external_global_definitions_table[21], &g_hs_external_global_definitions_table[22], &g_hs_external_global_definitions_table[23],
	&g_hs_external_global_definitions_table[24], &g_hs_external_global_definitions_table[25], &g_hs_external_global_definitions_table[26], &g_hs_external_global_definitions_table[27], &g_hs_external_global_definitions_table[28], &g_hs_external_global_definitions_table[29], &g_hs_external_global_definitions_table[30], &g_hs_external_global_definitions_table[31],
	&g_hs_external_global_definitions_table[32], &g_hs_external_global_definitions_table[33], &g_hs_external_global_definitions_table[34], &g_hs_external_global_definitions_table[35], &g_hs_external_global_definitions_table[36], &g_hs_external_global_definitions_table[37], &g_hs_external_global_definitions_table[38], &g_hs_external_global_definitions_table[39],
	&g_hs_external_global_definitions_table[40], &g_hs_external_global_definitions_table[41], &g_hs_external_global_definitions_table[42], &g_hs_external_global_definitions_table[43], &g_hs_external_global_definitions_table[44], &g_hs_external_global_definitions_table[45], &g_hs_external_global_definitions_table[46], &g_hs_external_global_definitions_table[47],
	&g_hs_external_global_definitions_table[48], &g_hs_external_global_definitions_table[49], &g_hs_external_global_definitions_table[50], &g_hs_external_global_definitions_table[51], &g_hs_external_global_definitions_table[52], &g_hs_external_global_definitions_table[53], &g_hs_external_global_definitions_table[54], &g_hs_external_global_definitions_table[55],
	&g_hs_external_global_definitions_table[56], &g_hs_external_global_definitions_table[57], &g_hs_external_global_definitions_table[58], &g_hs_external_global_definitions_table[59], &g_hs_external_global_definitions_table[60], &g_hs_external_global_definitions_table[61], &g_hs_external_global_definitions_table[62], &g_hs_external_global_definitions_table[63],
	&g_hs_external_global_definitions_table[64], &g_hs_external_global_definitions_table[65], &g_hs_external_global_definitions_table[66], &g_hs_external_global_definitions_table[67], &g_hs_external_global_definitions_table[68], &g_hs_external_global_definitions_table[69], &g_hs_external_global_definitions_table[70], &g_hs_external_global_definitions_table[71],
	&g_hs_external_global_definitions_table[72], &g_hs_external_global_definitions_table[73], &g_hs_external_global_definitions_table[74], &g_hs_external_global_definitions_table[75], &g_hs_external_global_definitions_table[76], &g_hs_external_global_definitions_table[77], &g_hs_external_global_definitions_table[78], &g_hs_external_global_definitions_table[79],
	&g_hs_external_global_definitions_table[80], &g_hs_external_global_definitions_table[81], &g_hs_external_global_definitions_table[82], &g_hs_external_global_definitions_table[83], &g_hs_external_global_definitions_table[84], &g_hs_external_global_definitions_table[85], &g_hs_external_global_definitions_table[86], &g_hs_external_global_definitions_table[87],
	&g_hs_external_global_definitions_table[88], &g_hs_external_global_definitions_table[89], &g_hs_external_global_definitions_table[90], &g_hs_external_global_definitions_table[91], &g_hs_external_global_definitions_table[92], &g_hs_external_global_definitions_table[93], &g_hs_external_global_definitions_table[94], &g_hs_external_global_definitions_table[95],
	&g_hs_external_global_definitions_table[96], &g_hs_external_global_definitions_table[97], &g_hs_external_global_definitions_table[98], &g_hs_external_global_definitions_table[99], &g_hs_external_global_definitions_table[100], &g_hs_external_global_definitions_table[101], &g_hs_external_global_definitions_table[102], &g_hs_external_global_definitions_table[103],
	&g_hs_external_global_definitions_table[104], &g_hs_external_global_definitions_table[105], &g_hs_external_global_definitions_table[106], &g_hs_external_global_definitions_table[107], &g_hs_external_global_definitions_table[108], &g_hs_external_global_definitions_table[109], &g_hs_external_global_definitions_table[110], &g_hs_external_global_definitions_table[111],
	&g_hs_external_global_definitions_table[112], &g_hs_external_global_definitions_table[113], &g_hs_external_global_definitions_table[114], &g_hs_external_global_definitions_table[115], &g_hs_external_global_definitions_table[116], &g_hs_external_global_definitions_table[117], &g_hs_external_global_definitions_table[118], &g_hs_external_global_definitions_table[119],
	&g_hs_external_global_definitions_table[120], &g_hs_external_global_definitions_table[121], &g_hs_external_global_definitions_table[122], &g_hs_external_global_definitions_table[123], &g_hs_external_global_definitions_table[124], &g_hs_external_global_definitions_table[125], &g_hs_external_global_definitions_table[126], &g_hs_external_global_definitions_table[127],
	&g_hs_external_global_definitions_table[128], &g_hs_external_global_definitions_table[129], &g_hs_external_global_definitions_table[130], &g_hs_external_global_definitions_table[131], &g_hs_external_global_definitions_table[132], &g_hs_external_global_definitions_table[133], &g_hs_external_global_definitions_table[134], &g_hs_external_global_definitions_table[135],
	&g_hs_external_global_definitions_table[136], &g_hs_external_global_definitions_table[137], &g_hs_external_global_definitions_table[138], &g_hs_external_global_definitions_table[139], &g_hs_external_global_definitions_table[140], &g_hs_external_global_definitions_table[141], &g_hs_external_global_definitions_table[142], &g_hs_external_global_definitions_table[143],
	&g_hs_external_global_definitions_table[144], &g_hs_external_global_definitions_table[145], &g_hs_external_global_definitions_table[146], &g_hs_external_global_definitions_table[147], &g_hs_external_global_definitions_table[148], &g_hs_external_global_definitions_table[149], &g_hs_external_global_definitions_table[150], &g_hs_external_global_definitions_table[151],
	&g_hs_external_global_definitions_table[152], &g_hs_external_global_definitions_table[153], &g_hs_external_global_definitions_table[154], &g_hs_external_global_definitions_table[155], &g_hs_external_global_definitions_table[156], &g_hs_external_global_definitions_table[157], &g_hs_external_global_definitions_table[158], &g_hs_external_global_definitions_table[159],
	&g_hs_external_global_definitions_table[160], &g_hs_external_global_definitions_table[161], &g_hs_external_global_definitions_table[162], &g_hs_external_global_definitions_table[163], &g_hs_external_global_definitions_table[164], &g_hs_external_global_definitions_table[165], &g_hs_external_global_definitions_table[166], &g_hs_external_global_definitions_table[167],
	&g_hs_external_global_definitions_table[168], &g_hs_external_global_definitions_table[169], &g_hs_external_global_definitions_table[170], &g_hs_external_global_definitions_table[171], &g_hs_external_global_definitions_table[172], &g_hs_external_global_definitions_table[173], &g_hs_external_global_definitions_table[174], &g_hs_external_global_definitions_table[175],
	&g_hs_external_global_definitions_table[176], &g_hs_external_global_definitions_table[177], &g_hs_external_global_definitions_table[178], &g_hs_external_global_definitions_table[179], &g_hs_external_global_definitions_table[180], &g_hs_external_global_definitions_table[181], &g_hs_external_global_definitions_table[182], &g_hs_external_global_definitions_table[183],
	&g_hs_external_global_definitions_table[184], &g_hs_external_global_definitions_table[185], &g_hs_external_global_definitions_table[186], &g_hs_external_global_definitions_table[187], &g_hs_external_global_definitions_table[188], &g_hs_external_global_definitions_table[189], &g_hs_external_global_definitions_table[190], &g_hs_external_global_definitions_table[191],
	&g_hs_external_global_definitions_table[192], &g_hs_external_global_definitions_table[193], &g_hs_external_global_definitions_table[194], &g_hs_external_global_definitions_table[195], &g_hs_external_global_definitions_table[196], &g_hs_external_global_definitions_table[197], &g_hs_external_global_definitions_table[198], &g_hs_external_global_definitions_table[199],
	&g_hs_external_global_definitions_table[200], &g_hs_external_global_definitions_table[201], &g_hs_external_global_definitions_table[202], &g_hs_external_global_definitions_table[203], &g_hs_external_global_definitions_table[204], &g_hs_external_global_definitions_table[205], &g_hs_external_global_definitions_table[206], &g_hs_external_global_definitions_table[207],
	&g_hs_external_global_definitions_table[208], &g_hs_external_global_definitions_table[209], &g_hs_external_global_definitions_table[210], &g_hs_external_global_definitions_table[211], &g_hs_external_global_definitions_table[212], &g_hs_external_global_definitions_table[213], &g_hs_external_global_definitions_table[214], &g_hs_external_global_definitions_table[215],
	&g_hs_external_global_definitions_table[216], &g_hs_external_global_definitions_table[217], &g_hs_external_global_definitions_table[218], &g_hs_external_global_definitions_table[219], &g_hs_external_global_definitions_table[220], &g_hs_external_global_definitions_table[221], &g_hs_external_global_definitions_table[222], &g_hs_external_global_definitions_table[223],
	&g_hs_external_global_definitions_table[224], &g_hs_external_global_definitions_table[225], &g_hs_external_global_definitions_table[226], &g_hs_external_global_definitions_table[227], &g_hs_external_global_definitions_table[228], &g_hs_external_global_definitions_table[229], &g_hs_external_global_definitions_table[230], &g_hs_external_global_definitions_table[231],
	&g_hs_external_global_definitions_table[232], &g_hs_external_global_definitions_table[233], &g_hs_external_global_definitions_table[234], &g_hs_external_global_definitions_table[235], &g_hs_external_global_definitions_table[236], &g_hs_external_global_definitions_table[237], &g_hs_external_global_definitions_table[238], &g_hs_external_global_definitions_table[239],
	&g_hs_external_global_definitions_table[240], &g_hs_external_global_definitions_table[241], &g_hs_external_global_definitions_table[242], &g_hs_external_global_definitions_table[243], &g_hs_external_global_definitions_table[244], &g_hs_external_global_definitions_table[245], &g_hs_external_global_definitions_table[246], &g_hs_external_global_definitions_table[247],
	&g_hs_external_global_definitions_table[248], &g_hs_external_global_definitions_table[249], &g_hs_external_global_definitions_table[250], &g_hs_external_global_definitions_table[251], &g_hs_external_global_definitions_table[252], &g_hs_external_global_definitions_table[253], &g_hs_external_global_definitions_table[254], &g_hs_external_global_definitions_table[255],
	&g_hs_external_global_definitions_table[256], &g_hs_external_global_definitions_table[257], &g_hs_external_global_definitions_table[258], &g_hs_external_global_definitions_table[259], &g_hs_external_global_definitions_table[260], &g_hs_external_global_definitions_table[261], &g_hs_external_global_definitions_table[262], &g_hs_external_global_definitions_table[263],
	&g_hs_external_global_definitions_table[264], &g_hs_external_global_definitions_table[265], &g_hs_external_global_definitions_table[266], &g_hs_external_global_definitions_table[267], &g_hs_external_global_definitions_table[268], &g_hs_external_global_definitions_table[269], &g_hs_external_global_definitions_table[270], &g_hs_external_global_definitions_table[271],
	&g_hs_external_global_definitions_table[272], &g_hs_external_global_definitions_table[273], &g_hs_external_global_definitions_table[274], &g_hs_external_global_definitions_table[275], &g_hs_external_global_definitions_table[276], &g_hs_external_global_definitions_table[277], &g_hs_external_global_definitions_table[278], &g_hs_external_global_definitions_table[279],
	&g_hs_external_global_definitions_table[280], &g_hs_external_global_definitions_table[281], &g_hs_external_global_definitions_table[282], &g_hs_external_global_definitions_table[283], &g_hs_external_global_definitions_table[284], &g_hs_external_global_definitions_table[285], &g_hs_external_global_definitions_table[286], &g_hs_external_global_definitions_table[287],
	&g_hs_external_global_definitions_table[288], &g_hs_external_global_definitions_table[289], &g_hs_external_global_definitions_table[290], &g_hs_external_global_definitions_table[291], &g_hs_external_global_definitions_table[292], &g_hs_external_global_definitions_table[293], &g_hs_external_global_definitions_table[294], &g_hs_external_global_definitions_table[295],
	&g_hs_external_global_definitions_table[296], &g_hs_external_global_definitions_table[297], &g_hs_external_global_definitions_table[298], &g_hs_external_global_definitions_table[299], &g_hs_external_global_definitions_table[300], &g_hs_external_global_definitions_table[301], &g_hs_external_global_definitions_table[302], &g_hs_external_global_definitions_table[303],
	&g_hs_external_global_definitions_table[304], &g_hs_external_global_definitions_table[305], &g_hs_external_global_definitions_table[306], &g_hs_external_global_definitions_table[307], &g_hs_external_global_definitions_table[308], &g_hs_external_global_definitions_table[309], &g_hs_external_global_definitions_table[310], &g_hs_external_global_definitions_table[311],
	&g_hs_external_global_definitions_table[312], &g_hs_external_global_definitions_table[313], &g_hs_external_global_definitions_table[314], &g_hs_external_global_definitions_table[315], &g_hs_external_global_definitions_table[316], &g_hs_external_global_definitions_table[317], &g_hs_external_global_definitions_table[318], &g_hs_external_global_definitions_table[319],
	&g_hs_external_global_definitions_table[320], &g_hs_external_global_definitions_table[321], &g_hs_external_global_definitions_table[322], &g_hs_external_global_definitions_table[323], &g_hs_external_global_definitions_table[324], &g_hs_external_global_definitions_table[325], &g_hs_external_global_definitions_table[326], &g_hs_external_global_definitions_table[327],
	&g_hs_external_global_definitions_table[328], &g_hs_external_global_definitions_table[329], &g_hs_external_global_definitions_table[330], &g_hs_external_global_definitions_table[331], &g_hs_external_global_definitions_table[332], &g_hs_external_global_definitions_table[333], &g_hs_external_global_definitions_table[334], &g_hs_external_global_definitions_table[335],
	&g_hs_external_global_definitions_table[336], &g_hs_external_global_definitions_table[337], &g_hs_external_global_definitions_table[338], &g_hs_external_global_definitions_table[339], &g_hs_external_global_definitions_table[340], &g_hs_external_global_definitions_table[341], &g_hs_external_global_definitions_table[342], &g_hs_external_global_definitions_table[343],
	&g_hs_external_global_definitions_table[344], &g_hs_external_global_definitions_table[345], &g_hs_external_global_definitions_table[346], &g_hs_external_global_definitions_table[347], &g_hs_external_global_definitions_table[348], &g_hs_external_global_definitions_table[349], &g_hs_external_global_definitions_table[350], &g_hs_external_global_definitions_table[351],
	&g_hs_external_global_definitions_table[352], &g_hs_external_global_definitions_table[353], &g_hs_external_global_definitions_table[354], &g_hs_external_global_definitions_table[355], &g_hs_external_global_definitions_table[356], &g_hs_external_global_definitions_table[357], &g_hs_external_global_definitions_table[358], &g_hs_external_global_definitions_table[359],
	&g_hs_external_global_definitions_table[360], &g_hs_external_global_definitions_table[361], &g_hs_external_global_definitions_table[362], &g_hs_external_global_definitions_table[363], &g_hs_external_global_definitions_table[364], &g_hs_external_global_definitions_table[365], &g_hs_external_global_definitions_table[366], &g_hs_external_global_definitions_table[367],
	&g_hs_external_global_definitions_table[368], &g_hs_external_global_definitions_table[369], &g_hs_external_global_definitions_table[370], &g_hs_external_global_definitions_table[371], &g_hs_external_global_definitions_table[372], &g_hs_external_global_definitions_table[373], &g_hs_external_global_definitions_table[374], &g_hs_external_global_definitions_table[375],
	&g_hs_external_global_definitions_table[376], &g_hs_external_global_definitions_table[377], &g_hs_external_global_definitions_table[378], &g_hs_external_global_definitions_table[379], &g_hs_external_global_definitions_table[380], &g_hs_external_global_definitions_table[381], &g_hs_external_global_definitions_table[382], &g_hs_external_global_definitions_table[383],
	&g_hs_external_global_definitions_table[384], &g_hs_external_global_definitions_table[385], &g_hs_external_global_definitions_table[386], &g_hs_external_global_definitions_table[387], &g_hs_external_global_definitions_table[388], &g_hs_external_global_definitions_table[389], &g_hs_external_global_definitions_table[390], &g_hs_external_global_definitions_table[391],
	&g_hs_external_global_definitions_table[392], &g_hs_external_global_definitions_table[393], &g_hs_external_global_definitions_table[394], &g_hs_external_global_definitions_table[395], &g_hs_external_global_definitions_table[396], &g_hs_external_global_definitions_table[397], &g_hs_external_global_definitions_table[398], &g_hs_external_global_definitions_table[399],
	&g_hs_external_global_definitions_table[400], &g_hs_external_global_definitions_table[401], &g_hs_external_global_definitions_table[402], &g_hs_external_global_definitions_table[403], &g_hs_external_global_definitions_table[404], &g_hs_external_global_definitions_table[405], &g_hs_external_global_definitions_table[406], &g_hs_external_global_definitions_table[407],
	&g_hs_external_global_definitions_table[408], &g_hs_external_global_definitions_table[409], &g_hs_external_global_definitions_table[410], &g_hs_external_global_definitions_table[411], &g_hs_external_global_definitions_table[412], &g_hs_external_global_definitions_table[413], &g_hs_external_global_definitions_table[414], &g_hs_external_global_definitions_table[415],
	&g_hs_external_global_definitions_table[416], &g_hs_external_global_definitions_table[417], &g_hs_external_global_definitions_table[418], &g_hs_external_global_definitions_table[419], &g_hs_external_global_definitions_table[420], &g_hs_external_global_definitions_table[421], &g_hs_external_global_definitions_table[422], &g_hs_external_global_definitions_table[423],
	&g_hs_external_global_definitions_table[424], &g_hs_external_global_definitions_table[425], &g_hs_external_global_definitions_table[426], &g_hs_external_global_definitions_table[427], &g_hs_external_global_definitions_table[428], &g_hs_external_global_definitions_table[429], &g_hs_external_global_definitions_table[430], &g_hs_external_global_definitions_table[431],
	&g_hs_external_global_definitions_table[432], &g_hs_external_global_definitions_table[433], &g_hs_external_global_definitions_table[434], &g_hs_external_global_definitions_table[435], &g_hs_external_global_definitions_table[436], &g_hs_external_global_definitions_table[437], &g_hs_external_global_definitions_table[438], &g_hs_external_global_definitions_table[439],
	&g_hs_external_global_definitions_table[440], &g_hs_external_global_definitions_table[441], &g_hs_external_global_definitions_table[442], &g_hs_external_global_definitions_table[443], &g_hs_external_global_definitions_table[444], &g_hs_external_global_definitions_table[445], &g_hs_external_global_definitions_table[446], &g_hs_external_global_definitions_table[447],
	&g_hs_external_global_definitions_table[448], &g_hs_external_global_definitions_table[449], &g_hs_external_global_definitions_table[450], &g_hs_external_global_definitions_table[451], &g_hs_external_global_definitions_table[452], &g_hs_external_global_definitions_table[453], &g_hs_external_global_definitions_table[454], &g_hs_external_global_definitions_table[455],
	&g_hs_external_global_definitions_table[456], &g_hs_external_global_definitions_table[457], &g_hs_external_global_definitions_table[458], &g_hs_external_global_definitions_table[459], &g_hs_external_global_definitions_table[460], &g_hs_external_global_definitions_table[461], &g_hs_external_global_definitions_table[462], &g_hs_external_global_definitions_table[463],
	&g_hs_external_global_definitions_table[464], &g_hs_external_global_definitions_table[465], &g_hs_external_global_definitions_table[466], &g_hs_external_global_definitions_table[467], &g_hs_external_global_definitions_table[468], &g_hs_external_global_definitions_table[469], &g_hs_external_global_definitions_table[470], &g_hs_external_global_definitions_table[471],
	&g_hs_external_global_definitions_table[472], &g_hs_external_global_definitions_table[473], &g_hs_external_global_definitions_table[474], &g_hs_external_global_definitions_table[475], &g_hs_external_global_definitions_table[476], &g_hs_external_global_definitions_table[477], &g_hs_external_global_definitions_table[478], &g_hs_external_global_definitions_table[479],
	&g_hs_external_global_definitions_table[480], &g_hs_external_global_definitions_table[481], &g_hs_external_global_definitions_table[482], &g_hs_external_global_definitions_table[483], &g_hs_external_global_definitions_table[484], &g_hs_external_global_definitions_table[485], &g_hs_external_global_definitions_table[486], &g_hs_external_global_definitions_table[487],
	&g_hs_external_global_definitions_table[488], &g_hs_external_global_definitions_table[489], &g_hs_external_global_definitions_table[490], &g_hs_external_global_definitions_table[491], &g_hs_external_global_definitions_table[492], &g_hs_external_global_definitions_table[493], &g_hs_external_global_definitions_table[494], &g_hs_external_global_definitions_table[495],
	&g_hs_external_global_definitions_table[496], &g_hs_external_global_definitions_table[497], &g_hs_external_global_definitions_table[498], &g_hs_external_global_definitions_table[499], &g_hs_external_global_definitions_table[500], &g_hs_external_global_definitions_table[501], &g_hs_external_global_definitions_table[502], &g_hs_external_global_definitions_table[503],
	&g_hs_external_global_definitions_table[504], &g_hs_external_global_definitions_table[505], &g_hs_external_global_definitions_table[506], &g_hs_external_global_definitions_table[507], &g_hs_external_global_definitions_table[508], &g_hs_external_global_definitions_table[509], &g_hs_external_global_definitions_table[510], &g_hs_external_global_definitions_table[511],
	&g_hs_external_global_definitions_table[512], &g_hs_external_global_definitions_table[513], &g_hs_external_global_definitions_table[514], &g_hs_external_global_definitions_table[515], &g_hs_external_global_definitions_table[516], &g_hs_external_global_definitions_table[517], &g_hs_external_global_definitions_table[518], &g_hs_external_global_definitions_table[519],
	&g_hs_external_global_definitions_table[520], &g_hs_external_global_definitions_table[521], &g_hs_external_global_definitions_table[522], &g_hs_external_global_definitions_table[523], &g_hs_external_global_definitions_table[524], &g_hs_external_global_definitions_table[525], &g_hs_external_global_definitions_table[526], &g_hs_external_global_definitions_table[527],
	&g_hs_external_global_definitions_table[528], &g_hs_external_global_definitions_table[529], &g_hs_external_global_definitions_table[530], &g_hs_external_global_definitions_table[531], &g_hs_external_global_definitions_table[532], &g_hs_external_global_definitions_table[533], &g_hs_external_global_definitions_table[534], &g_hs_external_global_definitions_table[535],
	&g_hs_external_global_definitions_table[536], &g_hs_external_global_definitions_table[537], &g_hs_external_global_definitions_table[538], &g_hs_external_global_definitions_table[539], &g_hs_external_global_definitions_table[540], &g_hs_external_global_definitions_table[541], &g_hs_external_global_definitions_table[542], &g_hs_external_global_definitions_table[543],
	&g_hs_external_global_definitions_table[544], &g_hs_external_global_definitions_table[545], &g_hs_external_global_definitions_table[546], &g_hs_external_global_definitions_table[547], &g_hs_external_global_definitions_table[548], &g_hs_external_global_definitions_table[549], &g_hs_external_global_definitions_table[550], &g_hs_external_global_definitions_table[551],
	&g_hs_external_global_definitions_table[552], &g_hs_external_global_definitions_table[553], &g_hs_external_global_definitions_table[554], &g_hs_external_global_definitions_table[555], &g_hs_external_global_definitions_table[556], &g_hs_external_global_definitions_table[557], &g_hs_external_global_definitions_table[558], &g_hs_external_global_definitions_table[559],
	&g_hs_external_global_definitions_table[560], &g_hs_external_global_definitions_table[561], &g_hs_external_global_definitions_table[562], &g_hs_external_global_definitions_table[563], &g_hs_external_global_definitions_table[564], &g_hs_external_global_definitions_table[565], &g_hs_external_global_definitions_table[566], &g_hs_external_global_definitions_table[567],
	&g_hs_external_global_definitions_table[568], &g_hs_external_global_definitions_table[569], &g_hs_external_global_definitions_table[570], &g_hs_external_global_definitions_table[571], &g_hs_external_global_definitions_table[572], &g_hs_external_global_definitions_table[573], &g_hs_external_global_definitions_table[574], &g_hs_external_global_definitions_table[575],
	&g_hs_external_global_definitions_table[576], &g_hs_external_global_definitions_table[577], &g_hs_external_global_definitions_table[578], &g_hs_external_global_definitions_table[579], &g_hs_external_global_definitions_table[580], &g_hs_external_global_definitions_table[581], &g_hs_external_global_definitions_table[582], &g_hs_external_global_definitions_table[583],
	&g_hs_external_global_definitions_table[584], &g_hs_external_global_definitions_table[585], &g_hs_external_global_definitions_table[586], &g_hs_external_global_definitions_table[587], &g_hs_external_global_definitions_table[588], &g_hs_external_global_definitions_table[589], &g_hs_external_global_definitions_table[590], &g_hs_external_global_definitions_table[591],
	&g_hs_external_global_definitions_table[592], &g_hs_external_global_definitions_table[593], &g_hs_external_global_definitions_table[594], &g_hs_external_global_definitions_table[595], &g_hs_external_global_definitions_table[596], &g_hs_external_global_definitions_table[597], &g_hs_external_global_definitions_table[598], &g_hs_external_global_definitions_table[599],
	&g_hs_external_global_definitions_table[600], &g_hs_external_global_definitions_table[601], &g_hs_external_global_definitions_table[602], &g_hs_external_global_definitions_table[603], &g_hs_external_global_definitions_table[604], &g_hs_external_global_definitions_table[605], &g_hs_external_global_definitions_table[606], &g_hs_external_global_definitions_table[607],
	&g_hs_external_global_definitions_table[608], &g_hs_external_global_definitions_table[609], &g_hs_external_global_definitions_table[610], &g_hs_external_global_definitions_table[611], &g_hs_external_global_definitions_table[612], &g_hs_external_global_definitions_table[613], &g_hs_external_global_definitions_table[614], &g_hs_external_global_definitions_table[615],
	&g_hs_external_global_definitions_table[616], &g_hs_external_global_definitions_table[617], &g_hs_external_global_definitions_table[618], &g_hs_external_global_definitions_table[619], &g_hs_external_global_definitions_table[620], &g_hs_external_global_definitions_table[621], &g_hs_external_global_definitions_table[622], &g_hs_external_global_definitions_table[623],
	&g_hs_external_global_definitions_table[624], &g_hs_external_global_definitions_table[625], &g_hs_external_global_definitions_table[626], &g_hs_external_global_definitions_table[627], &g_hs_external_global_definitions_table[628], &g_hs_external_global_definitions_table[629], &g_hs_external_global_definitions_table[630], &g_hs_external_global_definitions_table[631],
	&g_hs_external_global_definitions_table[632], &g_hs_external_global_definitions_table[633], &g_hs_external_global_definitions_table[634], &g_hs_external_global_definitions_table[635], &g_hs_external_global_definitions_table[636], &g_hs_external_global_definitions_table[637], &g_hs_external_global_definitions_table[638], &g_hs_external_global_definitions_table[639],
	&g_hs_external_global_definitions_table[640], &g_hs_external_global_definitions_table[641], &g_hs_external_global_definitions_table[642], &g_hs_external_global_definitions_table[643], &g_hs_external_global_definitions_table[644], &g_hs_external_global_definitions_table[645], &g_hs_external_global_definitions_table[646], &g_hs_external_global_definitions_table[647],
	&g_hs_external_global_definitions_table[648], &g_hs_external_global_definitions_table[649], &g_hs_external_global_definitions_table[650], &g_hs_external_global_definitions_table[651], &g_hs_external_global_definitions_table[652], &g_hs_external_global_definitions_table[653], &g_hs_external_global_definitions_table[654], &g_hs_external_global_definitions_table[655],
	&g_hs_external_global_definitions_table[656], &g_hs_external_global_definitions_table[657], &g_hs_external_global_definitions_table[658], &g_hs_external_global_definitions_table[659], &g_hs_external_global_definitions_table[660], &g_hs_external_global_definitions_table[661], &g_hs_external_global_definitions_table[662], &g_hs_external_global_definitions_table[663],
	&g_hs_external_global_definitions_table[664], &g_hs_external_global_definitions_table[665], &g_hs_external_global_definitions_table[666], &g_hs_external_global_definitions_table[667], &g_hs_external_global_definitions_table[668], &g_hs_external_global_definitions_table[669], &g_hs_external_global_definitions_table[670], &g_hs_external_global_definitions_table[671],
	&g_hs_external_global_definitions_table[672], &g_hs_external_global_definitions_table[673], &g_hs_external_global_definitions_table[674], &g_hs_external_global_definitions_table[675], &g_hs_external_global_definitions_table[676], &g_hs_external_global_definitions_table[677], &g_hs_external_global_definitions_table[678], &g_hs_external_global_definitions_table[679],
	&g_hs_external_global_definitions_table[680], &g_hs_external_global_definitions_table[681], &g_hs_external_global_definitions_table[682], &g_hs_external_global_definitions_table[683], &g_hs_external_global_definitions_table[684], &g_hs_external_global_definitions_table[685], &g_hs_external_global_definitions_table[686], &g_hs_external_global_definitions_table[687],
	&g_hs_external_global_definitions_table[688], &g_hs_external_global_definitions_table[689], &g_hs_external_global_definitions_table[690], &g_hs_external_global_definitions_table[691], &g_hs_external_global_definitions_table[692], &g_hs_external_global_definitions_table[693], &g_hs_external_global_definitions_table[694], &g_hs_external_global_definitions_table[695],
	&g_hs_external_global_definitions_table[696], &g_hs_external_global_definitions_table[697], &g_hs_external_global_definitions_table[698], &g_hs_external_global_definitions_table[699], &g_hs_external_global_definitions_table[700], &g_hs_external_global_definitions_table[701], &g_hs_external_global_definitions_table[702], &g_hs_external_global_definitions_table[703],
	&g_hs_external_global_definitions_table[704], &g_hs_external_global_definitions_table[705], &g_hs_external_global_definitions_table[706], &g_hs_external_global_definitions_table[707], &g_hs_external_global_definitions_table[708], &g_hs_external_global_definitions_table[709], &g_hs_external_global_definitions_table[710], &g_hs_external_global_definitions_table[711],
	&g_hs_external_global_definitions_table[712], &g_hs_external_global_definitions_table[713], &g_hs_external_global_definitions_table[714], &g_hs_external_global_definitions_table[715], &g_hs_external_global_definitions_table[716], &g_hs_external_global_definitions_table[717], &g_hs_external_global_definitions_table[718], &g_hs_external_global_definitions_table[719],
	&g_hs_external_global_definitions_table[720], &g_hs_external_global_definitions_table[721], &g_hs_external_global_definitions_table[722], &g_hs_external_global_definitions_table[723], &g_hs_external_global_definitions_table[724], &g_hs_external_global_definitions_table[725], &g_hs_external_global_definitions_table[726], &g_hs_external_global_definitions_table[727],
	&g_hs_external_global_definitions_table[728], &g_hs_external_global_definitions_table[729], &g_hs_external_global_definitions_table[730], &g_hs_external_global_definitions_table[731], &g_hs_external_global_definitions_table[732], &g_hs_external_global_definitions_table[733], &g_hs_external_global_definitions_table[734], &g_hs_external_global_definitions_table[735],
	&g_hs_external_global_definitions_table[736], &g_hs_external_global_definitions_table[737], &g_hs_external_global_definitions_table[738], &g_hs_external_global_definitions_table[739], &g_hs_external_global_definitions_table[740], &g_hs_external_global_definitions_table[741], &g_hs_external_global_definitions_table[742], &g_hs_external_global_definitions_table[743],
	&g_hs_external_global_definitions_table[744], &g_hs_external_global_definitions_table[745], &g_hs_external_global_definitions_table[746], &g_hs_external_global_definitions_table[747], &g_hs_external_global_definitions_table[748], &g_hs_external_global_definitions_table[749], &g_hs_external_global_definitions_table[750], &g_hs_external_global_definitions_table[751],
	&g_hs_external_global_definitions_table[752], &g_hs_external_global_definitions_table[753], &g_hs_external_global_definitions_table[754], &g_hs_external_global_definitions_table[755], &g_hs_external_global_definitions_table[756], &g_hs_external_global_definitions_table[757], &g_hs_external_global_definitions_table[758], &g_hs_external_global_definitions_table[759],
	&g_hs_external_global_definitions_table[760], &g_hs_external_global_definitions_table[761], &g_hs_external_global_definitions_table[762], &g_hs_external_global_definitions_table[763], &g_hs_external_global_definitions_table[764], &g_hs_external_global_definitions_table[765], &g_hs_external_global_definitions_table[766], &g_hs_external_global_definitions_table[767],
	&g_hs_external_global_definitions_table[768], &g_hs_external_global_definitions_table[769], &g_hs_external_global_definitions_table[770], &g_hs_external_global_definitions_table[771], &g_hs_external_global_definitions_table[772], &g_hs_external_global_definitions_table[773], &g_hs_external_global_definitions_table[774], &g_hs_external_global_definitions_table[775],
	&g_hs_external_global_definitions_table[776], &g_hs_external_global_definitions_table[777], &g_hs_external_global_definitions_table[778], &g_hs_external_global_definitions_table[779], &g_hs_external_global_definitions_table[780], &g_hs_external_global_definitions_table[781], &g_hs_external_global_definitions_table[782], &g_hs_external_global_definitions_table[783],
	&g_hs_external_global_definitions_table[784], &g_hs_external_global_definitions_table[785], &g_hs_external_global_definitions_table[786], &g_hs_external_global_definitions_table[787], &g_hs_external_global_definitions_table[788], &g_hs_external_global_definitions_table[789], &g_hs_external_global_definitions_table[790], &g_hs_external_global_definitions_table[791],
	&g_hs_external_global_definitions_table[792], &g_hs_external_global_definitions_table[793], &g_hs_external_global_definitions_table[794], &g_hs_external_global_definitions_table[795], &g_hs_external_global_definitions_table[796], &g_hs_external_global_definitions_table[797], &g_hs_external_global_definitions_table[798], &g_hs_external_global_definitions_table[799],
	&g_hs_external_global_definitions_table[800], &g_hs_external_global_definitions_table[801], &g_hs_external_global_definitions_table[802], &g_hs_external_global_definitions_table[803], &g_hs_external_global_definitions_table[804], &g_hs_external_global_definitions_table[805], &g_hs_external_global_definitions_table[806], &g_hs_external_global_definitions_table[807],
	&g_hs_external_global_definitions_table[808], &g_hs_external_global_definitions_table[809], &g_hs_external_global_definitions_table[810], &g_hs_external_global_definitions_table[811], &g_hs_external_global_definitions_table[812], &g_hs_external_global_definitions_table[813], &g_hs_external_global_definitions_table[814], &g_hs_external_global_definitions_table[815],
	&g_hs_external_global_definitions_table[816], &g_hs_external_global_definitions_table[817], &g_hs_external_global_definitions_table[818], &g_hs_external_global_definitions_table[819], &g_hs_external_global_definitions_table[820], &g_hs_external_global_definitions_table[821], &g_hs_external_global_definitions_table[822], &g_hs_external_global_definitions_table[823],
	&g_hs_external_global_definitions_table[824], &g_hs_external_global_definitions_table[825], &g_hs_external_global_definitions_table[826], &g_hs_external_global_definitions_table[827], &g_hs_external_global_definitions_table[828], &g_hs_external_global_definitions_table[829], &g_hs_external_global_definitions_table[830], &g_hs_external_global_definitions_table[831],
	&g_hs_external_global_definitions_table[832], &g_hs_external_global_definitions_table[833], &g_hs_external_global_definitions_table[834], &g_hs_external_global_definitions_table[835], &g_hs_external_global_definitions_table[836], &g_hs_external_global_definitions_table[837], &g_hs_external_global_definitions_table[838], &g_hs_external_global_definitions_table[839],
	&g_hs_external_global_definitions_table[840], &g_hs_external_global_definitions_table[841], &g_hs_external_global_definitions_table[842], &g_hs_external_global_definitions_table[843], &g_hs_external_global_definitions_table[844], &g_hs_external_global_definitions_table[845], &g_hs_external_global_definitions_table[846], &g_hs_external_global_definitions_table[847],
	&g_hs_external_global_definitions_table[848], &g_hs_external_global_definitions_table[849], &g_hs_external_global_definitions_table[850], &g_hs_external_global_definitions_table[851], &g_hs_external_global_definitions_table[852], &g_hs_external_global_definitions_table[853], &g_hs_external_global_definitions_table[854], &g_hs_external_global_definitions_table[855],
	&g_hs_external_global_definitions_table[856], &g_hs_external_global_definitions_table[857], &g_hs_external_global_definitions_table[858], &g_hs_external_global_definitions_table[859], &g_hs_external_global_definitions_table[860], &g_hs_external_global_definitions_table[861], &g_hs_external_global_definitions_table[862], &g_hs_external_global_definitions_table[863],
	&g_hs_external_global_definitions_table[864], &g_hs_external_global_definitions_table[865], &g_hs_external_global_definitions_table[866], &g_hs_external_global_definitions_table[867], &g_hs_external_global_definitions_table[868], &g_hs_external_global_definitions_table[869], &g_hs_external_global_definitions_table[870], &g_hs_external_global_definitions_table[871],
	&g_hs_external_global_definitions_table[872], &g_hs_external_global_definitions_table[873], &g_hs_external_global_definitions_table[874], &g_hs_external_global_definitions_table[875], &g_hs_external_global_definitions_table[876], &g_hs_external_global_definitions_table[877], &g_hs_external_global_definitions_table[878], &g_hs_external_global_definitions_table[879],
	&g_hs_external_global_definitions_table[880], &g_hs_external_global_definitions_table[881], &g_hs_external_global_definitions_table[882], &g_hs_external_global_definitions_table[883], &g_hs_external_global_definitions_table[884], &g_hs_external_global_definitions_table[885], &g_hs_external_global_definitions_table[886], &g_hs_external_global_definitions_table[887],
	&g_hs_external_global_definitions_table[888], &g_hs_external_global_definitions_table[889], &g_hs_external_global_definitions_table[890], &g_hs_external_global_definitions_table[891], &g_hs_external_global_definitions_table[892], &g_hs_external_global_definitions_table[893], &g_hs_external_global_definitions_table[894], &g_hs_external_global_definitions_table[895],
	&g_hs_external_global_definitions_table[896], &g_hs_external_global_definitions_table[897], &g_hs_external_global_definitions_table[898], &g_hs_external_global_definitions_table[899], &g_hs_external_global_definitions_table[900], &g_hs_external_global_definitions_table[901], &g_hs_external_global_definitions_table[902], &g_hs_external_global_definitions_table[903],
	&g_hs_external_global_definitions_table[904], &g_hs_external_global_definitions_table[905], &g_hs_external_global_definitions_table[906], &g_hs_external_global_definitions_table[907], &g_hs_external_global_definitions_table[908], &g_hs_external_global_definitions_table[909], &g_hs_external_global_definitions_table[910], &g_hs_external_global_definitions_table[911],
	&g_hs_external_global_definitions_table[912], &g_hs_external_global_definitions_table[913], &g_hs_external_global_definitions_table[914], &g_hs_external_global_definitions_table[915], &g_hs_external_global_definitions_table[916], &g_hs_external_global_definitions_table[917], &g_hs_external_global_definitions_table[918], &g_hs_external_global_definitions_table[919],
	&g_hs_external_global_definitions_table[920], &g_hs_external_global_definitions_table[921], &g_hs_external_global_definitions_table[922], &g_hs_external_global_definitions_table[923], &g_hs_external_global_definitions_table[924], &g_hs_external_global_definitions_table[925], &g_hs_external_global_definitions_table[926], &g_hs_external_global_definitions_table[927],
	&g_hs_external_global_definitions_table[928], &g_hs_external_global_definitions_table[929], &g_hs_external_global_definitions_table[930], &g_hs_external_global_definitions_table[931], &g_hs_external_global_definitions_table[932], &g_hs_external_global_definitions_table[933], &g_hs_external_global_definitions_table[934], &g_hs_external_global_definitions_table[935],
	&g_hs_external_global_definitions_table[936], &g_hs_external_global_definitions_table[937], &g_hs_external_global_definitions_table[938], &g_hs_external_global_definitions_table[939], &g_hs_external_global_definitions_table[940], &g_hs_external_global_definitions_table[941], &g_hs_external_global_definitions_table[942], &g_hs_external_global_definitions_table[943],
	&g_hs_external_global_definitions_table[944], &g_hs_external_global_definitions_table[945], &g_hs_external_global_definitions_table[946], &g_hs_external_global_definitions_table[947], &g_hs_external_global_definitions_table[948], &g_hs_external_global_definitions_table[949], &g_hs_external_global_definitions_table[950], &g_hs_external_global_definitions_table[951],
	&g_hs_external_global_definitions_table[952], &g_hs_external_global_definitions_table[953], &g_hs_external_global_definitions_table[954], &g_hs_external_global_definitions_table[955], &g_hs_external_global_definitions_table[956], &g_hs_external_global_definitions_table[957], &g_hs_external_global_definitions_table[958], &g_hs_external_global_definitions_table[959],
	&g_hs_external_global_definitions_table[960], &g_hs_external_global_definitions_table[961], &g_hs_external_global_definitions_table[962], &g_hs_external_global_definitions_table[963], &g_hs_external_global_definitions_table[964], &g_hs_external_global_definitions_table[965], &g_hs_external_global_definitions_table[966], &g_hs_external_global_definitions_table[967],
	&g_hs_external_global_definitions_table[968], &g_hs_external_global_definitions_table[969], &g_hs_external_global_definitions_table[970], &g_hs_external_global_definitions_table[971], &g_hs_external_global_definitions_table[972], &g_hs_external_global_definitions_table[973], &g_hs_external_global_definitions_table[974], &g_hs_external_global_definitions_table[975],
	&g_hs_external_global_definitions_table[976], &g_hs_external_global_definitions_table[977], &g_hs_external_global_definitions_table[978], &g_hs_external_global_definitions_table[979], &g_hs_external_global_definitions_table[980], &g_hs_external_global_definitions_table[981], &g_hs_external_global_definitions_table[982], &g_hs_external_global_definitions_table[983],
	&g_hs_external_global_definitions_table[984], &g_hs_external_global_definitions_table[985], &g_hs_external_global_definitions_table[986], &g_hs_external_global_definitions_table[987], &g_hs_external_global_definitions_table[988], &g_hs_external_global_definitions_table[989], &g_hs_external_global_definitions_table[990], &g_hs_external_global_definitions_table[991],
	&g_hs_external_global_definitions_table[992], &g_hs_external_global_definitions_table[993], &g_hs_external_global_definitions_table[994], &g_hs_external_global_definitions_table[995], &g_hs_external_global_definitions_table[996], &g_hs_external_global_definitions_table[997], &g_hs_external_global_definitions_table[998], &g_hs_external_global_definitions_table[999],
	&g_hs_external_global_definitions_table[1000], &g_hs_external_global_definitions_table[1001], &g_hs_external_global_definitions_table[1002], &g_hs_external_global_definitions_table[1003], &g_hs_external_global_definitions_table[1004], &g_hs_external_global_definitions_table[1005], &g_hs_external_global_definitions_table[1006], &g_hs_external_global_definitions_table[1007],
	&g_hs_external_global_definitions_table[1008], &g_hs_external_global_definitions_table[1009], &g_hs_external_global_definitions_table[1010], &g_hs_external_global_definitions_table[1011], &g_hs_external_global_definitions_table[1012], &g_hs_external_global_definitions_table[1013], &g_hs_external_global_definitions_table[1014], &g_hs_external_global_definitions_table[1015],
	&g_hs_external_global_definitions_table[1016], &g_hs_external_global_definitions_table[1017], &g_hs_external_global_definitions_table[1018], &g_hs_external_global_definitions_table[1019], &g_hs_external_global_definitions_table[1020], &g_hs_external_global_definitions_table[1021], &g_hs_external_global_definitions_table[1022], &g_hs_external_global_definitions_table[1023],
	&g_hs_external_global_definitions_table[1024], &g_hs_external_global_definitions_table[1025], &g_hs_external_global_definitions_table[1026], &g_hs_external_global_definitions_table[1027], &g_hs_external_global_definitions_table[1028], &g_hs_external_global_definitions_table[1029], &g_hs_external_global_definitions_table[1030], &g_hs_external_global_definitions_table[1031],
	&g_hs_external_global_definitions_table[1032], &g_hs_external_global_definitions_table[1033], &g_hs_external_global_definitions_table[1034], &g_hs_external_global_definitions_table[1035], &g_hs_external_global_definitions_table[1036], &g_hs_external_global_definitions_table[1037], &g_hs_external_global_definitions_table[1038], &g_hs_external_global_definitions_table[1039],
	&g_hs_external_global_definitions_table[1040], &g_hs_external_global_definitions_table[1041], &g_hs_external_global_definitions_table[1042], &g_hs_external_global_definitions_table[1043], &g_hs_external_global_definitions_table[1044], &g_hs_external_global_definitions_table[1045], &g_hs_external_global_definitions_table[1046], &g_hs_external_global_definitions_table[1047],
	&g_hs_external_global_definitions_table[1048], &g_hs_external_global_definitions_table[1049], &g_hs_external_global_definitions_table[1050], &g_hs_external_global_definitions_table[1051], &g_hs_external_global_definitions_table[1052]
};
char const *g_hs_empty_string_default = "";

extern char const g_hs_usage_object[] = "<object>";
extern char const g_hs_usage_expression[] = "<expression>";
extern char const g_hs_usage_script_name[] = "<script name>";
extern char const g_hs_usage_boolean_optional_short[] = "<boolean> [<short>]";
extern char const g_hs_usage_optional_script[] = "[<script>]";
extern char const g_hs_usage_short_optional_script[] = "<short> [<script>]";
extern char const g_hs_usage_two_expressions[] = "<expression> <expression>";
extern char const g_hs_usage_two_numbers[] = "<number> <number>";
extern char const g_hs_usage_numbers[] = "<number(s)>";
extern char const g_hs_usage_booleans[] = "<boolean(s)>";
extern char const g_hs_usage_variable_expression[] = "<variable name> <expression>";
extern char const g_hs_usage_cond_clauses[] = "(<boolean1> <result1>) [(<boolean2> <result2>) [...]]";
extern char const g_hs_usage_if_branches[] = "<boolean> <then> [<else>]";
extern char const g_hs_usage_expressions[] = "<expression(s)>";


long object_from_scenario_name(short index);

long hs_thread_allocate(long script_index, byte type);
void hs_thread_evaluate_expression(long thread_index, long *result, long expression_index);
long hs_global_get_value(short global_index);
long hs_cast_primitive_value(long thread_index, short value_type, short type, long value);
void hs_global_refresh_external(short global_index);

inline s_hs_thread *hs_thread_get(long thread_index)
{
	return (s_hs_thread *)(g_hs_threads->data + (thread_index & 0xffff) * sizeof(s_hs_thread));
}

inline s_hs_expression *hs_expression_get(long expression_index)
{
	return (s_hs_expression *)(g_hs_expression_nodes->data + (expression_index & 0xffff) * sizeof(s_hs_expression));
}

inline s_hs_script *hs_script_get(long script_index)
{
	return &((s_hs_scenario_view *)g_scenario)->scripts[script_index];
}

long hs_thread_for_script(short script_index);
void __stdcall hs_thread_wake(long thread_index);
void hs_thread_return_value(long thread_index, long value);

// The argument already holds the script index. Waking a missing or finished thread has no effect.
// @retail 0x208c40
void __stdcall hs_evaluate_wake_named_script(short function_index, long thread_index, bool initialize)
{
	s_hs_expression *expression = hs_expression_get(hs_thread_get(thread_index)->frame->expression_index);
	s_hs_expression *name = hs_expression_get(expression->value);
	s_hs_expression *argument = hs_expression_get(*(long *)((byte *)name + 8));
	long target = hs_thread_for_script((short)argument->value);
	if (target != NONE)
		hs_thread_wake(target);
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_wake_script_signature = { _hs_type_void, 2, hs_evaluate_wake_named_script, g_hs_usage_script_name, 0, { 0 } };

// The named script goes dormant even if it had finished. Without a script argument the caller sleeps.
// @retail 0x208750
void __stdcall hs_evaluate_suspend_script_until_woken(short function_index, long thread_index, bool initialize)
{
	s_hs_expression *expression = hs_expression_get(hs_thread_get(thread_index)->frame->expression_index);
	s_hs_expression *name = hs_expression_get(expression->value);
	long argument_index = *(long *)((byte *)name + 8);
	long target = thread_index;
	if (argument_index != NONE)
	{
		long script_index;
		hs_thread_evaluate_expression(thread_index, &script_index, argument_index);
		target = hs_thread_for_script((short)script_index);
	}
	if (target != NONE)
		hs_thread_get(target)->sleep_until = -2;
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_script_suspend_signature = { _hs_type_void, 2, hs_evaluate_suspend_script_until_woken, g_hs_usage_optional_script, 0, { 0 } };

long *__stdcall hs_evaluate_frame_collect_parameters(long thread_index, short parameter_count, short const *parameter_types, bool initialize);

// Each argument occupies four bytes, but equality tests use only this many bytes for its type.
extern short const g_hs_type_size_table[62] =
{
	0, 0, 0, 0, 0, 1, 4, 2, 4, 4, 2, 4, 4, 2, 2, 2,
	2, 2, 4, 4, 2, 2, 2, 2, 2, 2, 2, 2, 4, 4, 2, 4,
	4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 2, 2, 2, 2,
	2, 2, 4, 4, 4, 4, 4, 4, 2, 2, 2, 2, 2, 2
};

// The four ordering tests compare real numbers, even for two integer arguments.
// Large integers can therefore compare as equal after conversion.
// @retail 0x208570
void __stdcall hs_evaluate_numeric_comparison(short function_index, long thread_index, bool initialize)
{
	s_hs_expression *expression = hs_expression_get(hs_thread_get(thread_index)->frame->expression_index);
	s_hs_expression *name = hs_expression_get(expression->value);
	s_hs_expression *argument = hs_expression_get(*(long *)((byte *)name + 8));
	short type = argument->type;
	short types[2];
	types[1] = type;
	types[0] = type;
	long *values = hs_evaluate_frame_collect_parameters(thread_index, 2, types, initialize);
	if (values)
	{
		script_value result;
		bool comparison;
		switch (type)
		{
		case _hs_type_real:
		{
			real left = (real)*(real *)&values[0];
			real right = (real)*(real *)&values[1];
			switch (function_index)
			{
			case 15: comparison = left > right; break;
			case 16: comparison = left < right; break;
			case 17: comparison = left >= right; break;
			case 18: comparison = left <= right; break;
			default: comparison = false; break;
			}
			break;
		}
		case _hs_type_long_integer:
		{
			real left = (real)*(long *)&values[0];
			real right = (real)*(long *)&values[1];
			switch (function_index)
			{
			case 15: comparison = left > right; break;
			case 16: comparison = left < right; break;
			case 17: comparison = left >= right; break;
			case 18: comparison = left <= right; break;
			default: comparison = false; break;
			}
			break;
		}
		default:
		{
			real left = (real)*(short *)&values[0];
			real right = (real)*(short *)&values[1];
			switch (function_index)
			{
			case 15: comparison = left > right; break;
			case 16: comparison = left < right; break;
			case 17: comparison = left >= right; break;
			case 18: comparison = left <= right; break;
			default: comparison = false; break;
			}
			break;
		}
		}
#if GAME_BUILD
		/* The original sets only the low byte and leaves three bytes of stack data.
		   The PC version clears them so every build returns the same 32-bit value. */
		result.d = 0;
#endif
		result.b = comparison;
		hs_thread_return_value(thread_index, result.d);
	}
}

extern s_hs_builtin_signature const g_hs_greater_than_signature = { _hs_type_boolean, 2, hs_evaluate_numeric_comparison, g_hs_usage_two_numbers, 0, { 0 } };
extern s_hs_builtin_signature const g_hs_less_than_signature = { _hs_type_boolean, 2, hs_evaluate_numeric_comparison, g_hs_usage_two_numbers, 0, { 0 } };
extern s_hs_builtin_signature const g_hs_greater_or_equal_signature = { _hs_type_boolean, 2, hs_evaluate_numeric_comparison, g_hs_usage_two_numbers, 0, { 0 } };
extern s_hs_builtin_signature const g_hs_less_or_equal_signature = { _hs_type_boolean, 2, hs_evaluate_numeric_comparison, g_hs_usage_two_numbers, 0, { 0 } };

// Equality compares the stored bits of the two values. For real numbers this distinguishes
// positive and negative zero. Function 14 reverses the result for inequality.
// @retail 0x2084c0
void __stdcall hs_evaluate_compare_typed_values(short function_index, long thread_index, bool initialize)
{
	script_value result;
	s_hs_expression *expression = hs_expression_get(hs_thread_get(thread_index)->frame->expression_index);
	s_hs_expression *name = hs_expression_get(expression->value);
	s_hs_expression *argument = hs_expression_get(*(long *)((byte *)name + 8));
	short types[2];
	types[0] = types[1] = argument->type;
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, 2, types, initialize);
	if (arguments)
	{
		bool equal = memcmp(arguments, arguments + 1, g_hs_type_size_table[types[0]]) == 0;
		if (function_index == 14)
			equal = !equal;
#if GAME_BUILD
		/* The PC version clears the three unused bytes for a consistent result across builds. */
		result.d = 0;
#endif
		result.b = equal;
		hs_thread_return_value(thread_index, result.d);
	}
}

extern s_hs_builtin_signature const g_hs_equality_signature = { _hs_type_boolean, 2, hs_evaluate_compare_typed_values, g_hs_usage_two_expressions, 0, { 0 } };
extern s_hs_builtin_signature const g_hs_inequality_signature = { _hs_type_boolean, 2, hs_evaluate_compare_typed_values, g_hs_usage_two_expressions, 0, { 0 } };

extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)

// The AI resumes the root expression through hs_thread_run_if_due. This function returns
// the new thread index, or NONE if the script is not type 5 or the thread pool is full.
// @retail 0x209520
long hs_thread_start_command_script(short script_index)
{
	s_hs_script *script = hs_script_get(script_index);
	long thread_index = NONE;

	if (script->type == 5)
	{
		thread_index = hs_thread_allocate(script_index, 4);
		if (thread_index != NONE)
		{
			long *result = &hs_thread_get(thread_index)->result;
			// The barrier preserves the original's order of operations.
			_ReadWriteBarrier();
			hs_thread_evaluate_expression(thread_index, result, script->root_expression_index);
		}
	}
	return thread_index;
}
#pragma function(_ReadWriteBarrier)

// A dormant script starts asleep. All other threads start ready, including those with
// script_index set to NONE for a single expression.
// @retail 0x2097c0
long hs_thread_allocate(long script_index, byte type)
{
	long thread_index = record_pool_allocate(g_hs_threads);

	if (thread_index != NONE)
	{
		s_hs_thread *thread = hs_thread_get(thread_index);

		thread->frame = &thread->stack;
		thread->frame->next = NULL;
		thread->frame->size = 0;
		thread->frame->expression_index = NONE;
		thread->type = type;
		thread->script_index = script_index;
		thread->flags = 0;
		if (script_index != NONE && hs_script_get(script_index)->type == 1)
		{
			thread->sleep_until = -2;
		}
		else
		{
			thread->sleep_until = 0;
		}
	}
	return thread_index;
}

static inline void hs_thread_stack_adjust(long thread_index)
{
	s_hs_thread *thread = hs_thread_get(thread_index);
	s_hs_frame *frame = thread->frame;
	s_hs_frame *pushed = (s_hs_frame *)((byte *)frame + sizeof(s_hs_frame) + frame->size);

	pushed->next = frame;
	thread->frame = pushed;
	pushed->size = 0;
}

// Constants and globals fill the result slot immediately. A call saves the destination in the
// current frame and sets bit 0 so hs_thread_run initializes the new frame on its first visit.
// @retail 0x2099f0
void hs_thread_evaluate_expression(long thread_index, long *result, long expression_index)
{
	s_hs_thread *thread = hs_thread_get(thread_index);
	s_hs_expression *expression = hs_expression_get(expression_index);
	__assume(result != NULL);

	if (hs_expression_get(expression_index)->flags & 1)
	{
		if (expression->flags & 4)
		{
			word global_index = (word)expression->value;
			short type;

			if (global_index & 0x8000)
			{
				type = g_hs_builtin_global_lookup_table[global_index & 0x7fff]->type;
			}
			else
			{
				type = ((s_hs_scenario_view *)g_scenario)->globals[global_index & 0x7fff].type;
			}
			*result = hs_cast_primitive_value(thread_index, type, expression->type, hs_global_get_value(global_index));
		}
		else
		{
			*result = hs_cast_primitive_value(thread_index, expression->value_type, expression->type, expression->value);
		}
	}
	else
	{
		thread->frame->result = result;
		hs_thread_stack_adjust(thread_index);
		thread->flags |= 1;
		thread->frame->expression_index = expression_index;
	}
}

// An object name resolves directly to an object index when the caller expects an object.
// A request for an object list uses the same cast table as hs_thread_return_value.
// @retail 0x20a290
long hs_cast_primitive_value(long thread_index, short value_type, short type, long value)
{
	if (value_type != type && value_type != _hs_type_passthrough)
	{
		if (type < _hs_type_object_name || type > _hs_type_scenery_name)
		{
			if (type >= _hs_type_object && type <= _hs_type_scenery)
			{
				if (value_type >= _hs_type_object_name && value_type <= _hs_type_scenery_name)
				{
					return object_from_scenario_name((short)value);
				}
			}
			else
			{
				return g_hs_type_cast_table[type * 0x3e + value_type](value);
			}
		}
	}
	return value;
}

/* The running index starts at zero. The scheduler sets it to NONE at map start and
   hs_thread_run restores NONE between runs. */
long g_hs_running_thread_index;
bool g_hs_scheduler_active;

void hs_thread_return_value(long thread_index, long value);

/* Each visit to an evaluator reserves the same slots in the same order. Resetting the frame
   size leaves the values in place, so a parent can read a child's result when it resumes. */
static inline long *hs_frame_allocate_value(long thread_index)
{
	s_hs_frame *frame = hs_thread_get(thread_index)->frame;
	long *value = (long *)((byte *)frame + offsetof(s_hs_frame, local_values) + frame->size);

	frame->size += sizeof(long);
	return value;
}

// Only the selected branch runs. A false condition with no else branch returns zero.
// @retail 0x207ef0
void __stdcall hs_evaluate_select_conditional_branch(short function_index, long thread_index, bool initialize)
{
	s_hs_frame *const *frame_reference = &hs_thread_get(thread_index)->frame;
	long *condition = hs_frame_allocate_value(thread_index);
	long *branch = hs_frame_allocate_value(thread_index);
	long *value = hs_frame_allocate_value(thread_index);
	if (initialize)
	{
		*condition = 0;
		*branch = NONE;
		s_hs_expression *expression = hs_expression_get((*frame_reference)->expression_index);
		s_hs_expression *name = hs_expression_get(expression->value);
		hs_thread_evaluate_expression(thread_index, condition, *(long *)((byte *)name + 8));
	}
	else if (*branch == NONE)
	{
		if (*(bool *)condition)
		{
			s_hs_expression *expression = hs_expression_get((*frame_reference)->expression_index);
			s_hs_expression *name = hs_expression_get(expression->value);
			s_hs_expression *test = hs_expression_get(*(long *)((byte *)name + 8));
			*branch = *(long *)((byte *)test + 8);
		}
		else
		{
			s_hs_expression *expression = hs_expression_get((*frame_reference)->expression_index);
			s_hs_expression *name = hs_expression_get(expression->value);
			s_hs_expression *test = hs_expression_get(*(long *)((byte *)name + 8));
			s_hs_expression *then_expression = hs_expression_get(*(long *)((byte *)test + 8));
			*branch = *(long *)((byte *)then_expression + 8);
			if (*branch == NONE)
			{
				hs_thread_return_value(thread_index, 0);
				return;
			}
		}
		hs_thread_evaluate_expression(thread_index, value, *branch);
	}
	else
		hs_thread_return_value(thread_index, *value);
}

extern s_hs_builtin_signature const g_hs_conditional_branch_signature = { _hs_type_passthrough, 2, hs_evaluate_select_conditional_branch, g_hs_usage_if_branches, 0, { 0 } };

// The first real operand sets the running result. Arithmetic, minimum and maximum then
// combine it with each remaining operand from left to right.
// @retail 0x208310
void __stdcall hs_evaluate_combine_numeric_operands(short function_index, long thread_index, bool initialize)
{
	s_hs_frame *const *frame_reference = &hs_thread_get(thread_index)->frame;
	s_hs_frame *frame = *frame_reference;
	short *count = (short *)((byte *)frame + offsetof(s_hs_frame, local_values) + frame->size);
	frame->size += sizeof(short);
	long *next = hs_frame_allocate_value(thread_index);
	real *result;
	real *value = (real *)hs_frame_allocate_value(thread_index);
	result = (real *)hs_frame_allocate_value(thread_index);
	if (initialize)
	{
		*count = 0;
		s_hs_expression *expression = hs_expression_get((*frame_reference)->expression_index);
		s_hs_expression *name = hs_expression_get(expression->value);
		*next = *(long *)((byte *)name + 8);
	}
	else
	{
		real operand = *value;
		if (*count == 0)
			*result = operand;
		else switch (function_index)
		{
		case 7: *result += operand; break;
		case 8: *result -= operand; break;
		case 9: *result *= operand; break;
		case 10: *result /= operand; break;
		case 11: *result = *result > operand ? operand : *result; break;
		case 12: *result = *result > operand ? *result : operand; break;
		}
		(*count)++;
	}
	if (*next != NONE)
	{
		hs_thread_evaluate_expression(thread_index, (long *)value, *next);
		*next = *(long *)((byte *)hs_expression_get(*next) + 8);
	}
	else
	{
		script_value returned;
		returned.r = *result;
		hs_thread_return_value(thread_index, returned.d);
	}
}

extern s_hs_builtin_signature const g_hs_addition_signature = { _hs_type_real, 2, hs_evaluate_combine_numeric_operands, g_hs_usage_numbers, 0, { 0 } };
extern s_hs_builtin_signature const g_hs_subtraction_signature = { _hs_type_real, 2, hs_evaluate_combine_numeric_operands, g_hs_usage_two_numbers, 0, { 0 } };
extern s_hs_builtin_signature const g_hs_multiplication_signature = { _hs_type_real, 2, hs_evaluate_combine_numeric_operands, g_hs_usage_numbers, 0, { 0 } };
extern s_hs_builtin_signature const g_hs_division_signature = { _hs_type_real, 2, hs_evaluate_combine_numeric_operands, g_hs_usage_two_numbers, 0, { 0 } };
extern s_hs_builtin_signature const g_hs_minimum_signature = { _hs_type_real, 2, hs_evaluate_combine_numeric_operands, g_hs_usage_numbers, 0, { 0 } };
extern s_hs_builtin_signature const g_hs_maximum_signature = { _hs_type_real, 2, hs_evaluate_combine_numeric_operands, g_hs_usage_numbers, 0, { 0 } };

// AND stops at the first false operand. OR stops at the first true one.
// @retail 0x2081e0
void __stdcall hs_evaluate_and_or(short function_index, long thread_index, bool initialize)
{
	s_hs_thread *thread = hs_thread_get(thread_index);
	long *next = hs_frame_allocate_value(thread_index);
	long *value = hs_frame_allocate_value(thread_index);
	s_hs_frame *frame = hs_thread_get(thread_index)->frame;
	bool *result = (bool *)((byte *)frame + offsetof(s_hs_frame, local_values) + frame->size);
	frame->size++;
	bool conjunction = function_index == 5;
	if (initialize)
	{
		s_hs_expression *expression = hs_expression_get(thread->frame->expression_index);
		s_hs_expression *name = hs_expression_get(expression->value);
		*next = *(long *)((byte *)name + 8);
		*result = conjunction;
	}
	else
	{
		bool other = *(bool *)value;
		if (conjunction)
			*result = *result && other;
		else
			*result = *result || other;
	}
	if (*next != NONE && *result == conjunction)
	{
		hs_thread_evaluate_expression(thread_index, value, *next);
		*next = *(long *)((byte *)hs_expression_get(*next) + 8);
	}
	else
	{
		script_value returned;
#if GAME_BUILD
		/* The PC version clears the three unused bytes for a consistent result across builds. */
		returned.d = 0;
#endif
		returned.b = *result;
		hs_thread_return_value(thread_index, returned.d);
	}
}

extern s_hs_builtin_signature const g_hs_logical_and_signature = { _hs_type_boolean, 2, hs_evaluate_and_or, g_hs_usage_booleans, 0, { 0 } };
extern s_hs_builtin_signature const g_hs_logical_or_signature = { _hs_type_boolean, 2, hs_evaluate_and_or, g_hs_usage_booleans, 0, { 0 } };

// The delay is in thirtieths of a second. It applies to the caller unless a script is named.
// The first delay imposed on another thread saves its old wake time for hs_thread_wake.
// @retail 0x2087e0
void __stdcall hs_evaluate_delay_script_thread(short function_index, long thread_index, bool initialize)
{
	s_hs_frame *const *frame_reference = &hs_thread_get(thread_index)->frame;
	long *delay = hs_frame_allocate_value(thread_index);
	long *script = hs_frame_allocate_value(thread_index);
	s_hs_frame *frame = hs_thread_get(thread_index)->frame;
	short *state = (short *)((byte *)frame + offsetof(s_hs_frame, local_values) + frame->size);
	frame->size += sizeof(short);
	long target = thread_index;
	if (initialize)
	{
		s_hs_expression *expression = hs_expression_get((*frame_reference)->expression_index);
		s_hs_expression *name = hs_expression_get(expression->value);
		hs_thread_evaluate_expression(thread_index, delay, *(long *)((byte *)name + 8));
		*state = 0;
	}
	else
	{
		if (*state == 0)
		{
			s_hs_expression *expression = hs_expression_get((*frame_reference)->expression_index);
			s_hs_expression *name = hs_expression_get(expression->value);
			s_hs_expression *argument = hs_expression_get(*(long *)((byte *)name + 8));
			long script_expression = *(long *)((byte *)argument + 8);
			*state = 1;
			if (script_expression != NONE)
			{
				hs_thread_evaluate_expression(thread_index, script, script_expression);
				return;
			}
			*script = NONE;
		}
		if (*state != 0)
		{
			if (*(short *)script != NONE)
				target = hs_thread_for_script(*(short *)script);
			long delay_value;
			if (target != NONE && (delay_value = *(short *)delay) >= 0)
			{
				real seconds = (real)delay_value * 0.03333333507180214f;
				long ticks = real_to_long(seconds * (real)g_game_time_globals->ticks_per_second);
				if (ticks > 0)
				{
					s_hs_thread *thread = hs_thread_get(target);
					long until = g_game_time_globals->game_time + ticks;
					if (thread->sleep_until != NONE)
					{
						if (target != thread_index && !(thread->flags & 2))
						{
							thread->flags |= 2;
							*(long *)thread->saved_wake_time = thread->sleep_until;
						}
						hs_thread_get(target)->sleep_until = until;
					}
				}
			}
			hs_thread_return_value(thread_index, 0);
		}
	}
}

extern s_hs_builtin_signature const g_hs_script_delay_signature = { _hs_type_void, 2, hs_evaluate_delay_script_thread, g_hs_usage_short_optional_script, 0, { 0 } };

PRIVATE inline long hs_delay_ticks(long delay)
{
	real seconds = (real)delay * 0.03333333507180214f;

	return real_to_long(seconds * (real)g_game_time_globals->ticks_per_second);
}

// The interval and optional timeout use thirtieths of a second. The default is one second with
// no timeout. The thread sleeps at least one tick after starting a test, up to the deadline.
// It checks the result on the next visit, even if the test returned true immediately.
// @retail 0x2089b0
void __stdcall hs_evaluate_wait_for_condition(short function_index, long thread_index, bool initialize)
{
	s_hs_thread *thread = hs_thread_get(thread_index);
	long *condition = hs_frame_allocate_value(thread_index);
	long *interval = hs_frame_allocate_value(thread_index);
	long *timeout = hs_frame_allocate_value(thread_index);
	long *start = hs_frame_allocate_value(thread_index);
	s_hs_frame *frame = hs_thread_get(thread_index)->frame;
	short *state = (short *)((byte *)frame + offsetof(s_hs_frame, local_values) + frame->size);
	frame->size += sizeof(short);
	s_hs_expression *expression = hs_expression_get(thread->frame->expression_index);
	s_hs_expression *name = hs_expression_get(expression->value);
	s_hs_expression *test = hs_expression_get(*(long *)((byte *)name + 8));
	long optional = *(long *)((byte *)test + 8);
	if (initialize)
	{
		*(bool *)condition = false;
		*start = g_game_time_globals->game_time;
		*state = 0;
		*(short *)interval = 30;
		*timeout = NONE;
		if (optional != NONE)
		{
			hs_thread_evaluate_expression(thread_index, interval, optional);
			return;
		}
	}
	if (*state == 0)
	{
		*state = 1;
		if (optional != NONE)
		{
			long next = *(long *)((byte *)hs_expression_get(optional) + 8);
			if (next != NONE)
			{
				hs_thread_evaluate_expression(thread_index, timeout, next);
				return;
			}
		}
	}
	else if (*state != 1)
		return;
	long duration = NONE;
	if (*timeout != NONE)
		duration = hs_delay_ticks(*timeout);
	if (*(bool *)condition || (duration != NONE && g_game_time_globals->game_time >= *start + duration))
		hs_thread_return_value(thread_index, 0);
	else
	{
		expression = hs_expression_get(thread->frame->expression_index);
		name = hs_expression_get(expression->value);
		hs_thread_evaluate_expression(thread_index, condition, *(long *)((byte *)name + 8));
		long ticks = hs_delay_ticks(*(short *)interval);
		thread->sleep_until = g_game_time_globals->game_time + (ticks < 1 ? 1 : ticks);
		if (duration != NONE)
			thread->sleep_until = *start + duration > thread->sleep_until ? thread->sleep_until : *start + duration;
	}
}

extern s_hs_builtin_signature const g_hs_condition_wait_signature = { _hs_type_void, 2, hs_evaluate_wait_for_condition, g_hs_usage_boolean_optional_short, 0, { 0 } };

// Each choice starts at a random argument and wraps around to the first unused one.
// With 1 to 32 arguments, each runs once and the sequence returns the last result.
// @retail 0x207cf0
void __stdcall hs_evaluate_random_sequence(short function_index, long thread_index, bool initialize)
{
	s_hs_frame *const *frame_reference = &hs_thread_get(thread_index)->frame;
	s_hs_frame *frame = *frame_reference;
	short size = frame->size;
	short *count = (short *)((byte *)frame + offsetof(s_hs_frame, local_values) + size);
	frame->size = size + sizeof(short);
	// The mask has one 32-bit slot. Beyond 32 arguments it overlaps the result slot.
	dword *used = (dword *)hs_frame_allocate_value(thread_index);
	long *result = hs_frame_allocate_value(thread_index);
	if (initialize)
	{
		s_hs_expression *expression = hs_expression_get((*frame_reference)->expression_index);
		s_hs_expression *name = hs_expression_get(expression->value);
		long next = *(long *)((byte *)name + 8);
		*count = 0;
		while (next != NONE)
		{
			next = *(long *)((byte *)hs_expression_get(next) + 8);
			(*count)++;
		}
		memset(used, 0, ((*count + 31) >> 5) * sizeof(dword));
	}
	short choice_count = *count;
	g_random_seeds->deterministic_seed = g_random_seeds->deterministic_seed * 0x19660d + 0x3c6ef35f;
	short first = (short)(((g_random_seeds->deterministic_seed >> 16) * choice_count) >> 16);
	short offset = 0;
	for (; offset < *count; offset++)
	{
		short selected = (first + offset) % *count;
		if (!(used[selected >> 5] & (1 << (selected & 31))))
		{
			s_hs_expression *expression = hs_expression_get((*frame_reference)->expression_index);
			s_hs_expression *name = hs_expression_get(expression->value);
			long next = *(long *)((byte *)name + 8);
			for (short i = 0; i < selected; i++)
				next = *(long *)((byte *)hs_expression_get(next) + 8);
			hs_thread_evaluate_expression(thread_index, result, next);
			used[selected >> 5] |= 1 << (selected & 31);
			break;
		}
	}
	if (offset == *count)
		hs_thread_return_value(thread_index, *result);
}

extern s_hs_builtin_signature const g_hs_random_sequence_signature = { _hs_type_passthrough, 2, hs_evaluate_random_sequence, g_hs_usage_expressions, 0, { 0 } };

// The sequence runs in order and returns its last result, or zero if it has no expressions.
// @retail 0x207c20
void __stdcall hs_evaluate_sequence(short function_index, long thread_index, bool initialize)
{
	s_hs_thread *thread = hs_thread_get(thread_index);
	long *next = hs_frame_allocate_value(thread_index);
	long *result = hs_frame_allocate_value(thread_index);
	if (initialize)
	{
		s_hs_expression *expression = hs_expression_get(thread->frame->expression_index);
		s_hs_expression *name = hs_expression_get(expression->value);
		*next = *(long *)((byte *)name + 8);
		*result = 0;
	}
	if (*next != NONE)
	{
		hs_thread_evaluate_expression(thread_index, result, *next);
		*next = *(long *)((byte *)hs_expression_get(*next) + 8);
	}
	else
		hs_thread_return_value(thread_index, *result);
}

extern s_hs_builtin_signature const g_hs_sequence_signature = { _hs_type_passthrough, 2, hs_evaluate_sequence, g_hs_usage_expressions, 0, { 0 } };

// The masks cover objects, units, vehicles, weapons, devices and scenery in script type order.
extern short const g_hs_object_filter_mask_table[6] = { -1, 3, 2, 4, 0x380, 0x40 };

// A filter passes through an object index only if its type matches the mask. A mismatch returns NONE.
// @retail 0x208f10
void __stdcall hs_evaluate_object_filter_by_type(short function_index, long thread_index, bool initialize)
{
	s_hs_thread *thread = hs_thread_get(thread_index);
	s_hs_frame **frame_field = &thread->frame;
	s_hs_frame *frame = *frame_field;
	long *value = (long *)((byte *)frame + offsetof(s_hs_frame, local_values) + frame->size);
	frame->size += sizeof(long);
	if (initialize)
	{
		s_hs_expression *expression = hs_expression_get((*frame_field)->expression_index);
		s_hs_expression *name = hs_expression_get(expression->value);
		hs_thread_evaluate_expression(thread_index, value, *(long *)((byte *)name + 8));
	}
	else
	{
		long object_index = *value;
		if (object_index != NONE)
		{
			byte *object = *(byte **)(g_object_headers->data + (object_index & 0xffff) * 12 + 8);
			long type_mask = 1 << object[0xaa];
			if (g_hs_object_filter_mask_table[(short)(function_index - 23)] & type_mask)
				hs_thread_return_value(thread_index, object_index);
			else
				hs_thread_return_value(thread_index, NONE);
		}
		else
			hs_thread_return_value(thread_index, NONE);
	}
}

extern s_hs_builtin_signature const g_hs_unit_filter_signature = { _hs_type_unit, 2, hs_evaluate_object_filter_by_type, g_hs_usage_object, 0, { 0 } };

/* A nested script runs on the caller's thread. Its root expression fills a slot in the
   call frame, which passes the result back to the parent on the next visit. */
// @retail 0x209bf0
void hs_evaluate_thread_invoke_script(long thread_index, short script_index, bool initialize)
{
	s_hs_script *script = hs_script_get(script_index);
	long *value = hs_frame_allocate_value(thread_index);

	if (initialize)
	{
		hs_thread_evaluate_expression(thread_index, value, script->root_expression_index);
	}
	else
	{
		hs_thread_return_value(thread_index, *value);
	}
}

/* The interpreter resumes the top frame until the thread sleeps, finishes or the scheduler stops.
   Outside a running game it ignores waits for a future tick, but still honors negative sleep states. */
// @retail 0x209850
void hs_thread_run(long thread_index)
{
	s_hs_thread *thread = hs_thread_get(thread_index);
	s_hs_script *script = NULL;

	g_hs_running_thread_index = thread_index;
	if (thread->type == 0 || thread->type == 4)
	{
		script = hs_script_get(thread->script_index);
	}
	thread->sleep_until = 0;
	if (thread->frame == &thread->stack)
	{
		thread->frame->size = 0;
		hs_thread_evaluate_expression(thread_index, hs_frame_allocate_value(thread_index), script->root_expression_index);
	}
	while (thread->frame != &thread->stack && thread->sleep_until >= 0 &&
		(!g_current_game_options || !g_current_game_options->is_running || thread->sleep_until <= g_game_time_globals->game_time) && g_hs_scheduler_active)
	{
		s_hs_frame *frame = thread->frame;
		s_hs_expression *expression = hs_expression_get(frame->expression_index);
		bool initialize = (thread->flags & 1) != 0;

		frame->size = 0;
		thread->flags &= ~1;
		if (!(expression->flags & 2))
		{
			short function_index = expression->value_type;

			g_hs_functions_table[function_index]->evaluate(function_index, thread_index, initialize);
		}
		else
		{
			hs_evaluate_thread_invoke_script(thread_index, expression->value_type, initialize);
		}
	}
	if (thread->frame == &thread->stack)
	{
		if (thread->type == 0)
		{
			// Types 0 and 1 run once. Type 2 starts again at the root on its next turn.
			if (script->type == 0 || script->type == 1)
			{
				thread->sleep_until = NONE;
				g_hs_running_thread_index = NONE;
				return;
			}
		}
		else if (thread->type == 4)
		{
			thread->sleep_until = NONE;
			g_hs_running_thread_index = NONE;
			return;
		}
		else if (thread->type == 2)
		{
			record_pool_release(g_hs_threads, thread_index);
		}
	}
	g_hs_running_thread_index = NONE;
}

// The caller gets NONE if evaluation cannot start. Otherwise it gets the result slot even if
// the expression sleeps before writing a result. The temporary thread is always released.
// @retail 0x209490
long hs_evaluate_expression_immediately(long expression_index)
{
	long const *expression_reference = &expression_index;
	long result = NONE;
	if (g_hs_scheduler_active && *expression_reference != NONE)
	{
		long thread_index = hs_thread_allocate(NONE, 3);
		if (thread_index != NONE)
		{
			s_hs_thread *thread = hs_thread_get(thread_index);
			long *value = &thread->result;
			hs_thread_evaluate_expression(thread_index, value, *expression_reference);
			if (thread->flags & 1)
				hs_thread_run(thread_index);
			result = *value;
			record_pool_release(g_hs_threads, thread_index);
		}
	}
	return result;
}


extern s_record_pool *g_object_list_headers;
void hs_global_commit_value(short global_index);

/* The reference count in each 12-byte header tracks how many script variables hold the list. */
struct s_hs_object_list_header
{
    long unknown0;
    short reference_count;
    short unknown6;
    long unknown8;
};

// The expression writes directly into the global's slot. For an object list, assignment drops
// the old reference before evaluation and counts the new one afterward. The result is the value
// read back from the global after the write.
// @retail 0x208070
void __stdcall hs_evaluate_set_variable_from_expression(short function_index, long thread_index, bool initialize)
{
    s_hs_frame *frame = hs_thread_get(thread_index)->frame;
    s_hs_expression *expression = hs_expression_get(frame->expression_index);
    s_hs_expression *name = hs_expression_get(expression->value);
    long variable_index = *(long *)((byte *)name + 8);
    s_hs_expression *nodes = (s_hs_expression *)g_hs_expression_nodes->data;
    frame->size += 4;
    s_hs_expression *variable = &nodes[variable_index & 0xffff];
    long *global_index = &variable->value;
    word initial_index = (word)*global_index;
    short type = (initial_index & 0x8000) ? g_hs_builtin_global_lookup_table[initial_index & 0x7fff]->type :
        ((s_hs_scenario_view *)g_scenario)->globals[initial_index & 0x7fff].type;
    if (initialize)
    {
        if (type == _hs_type_object_list)
        {
            long list_index = hs_global_get_value(*global_index);
            if (list_index != NONE)
            {
                s_hs_object_list_header *list = &((s_hs_object_list_header *)g_object_list_headers->data)[list_index & 0xffff];
                list->reference_count--;
            }
        }
        long index = variable->value;
        long slot = (index & 0x8000) ? (index & 0x7fff) : (index & 0x7fff) + 0x41d;
        long *value = (long *)&((s_hs_global_value *)g_hs_global_values->data)[slot].value;
        // The extra reference preserves the original's code.
        long *const &kept = value;
        hs_thread_evaluate_expression(thread_index, kept, *(long *)((byte *)hs_expression_get(variable_index) + 8));
    }
    else
    {
        hs_global_commit_value(*global_index);
        if (type == _hs_type_object_list)
        {
            long list_index = hs_global_get_value(*global_index);
            if (list_index != NONE)
            {
                s_hs_object_list_header *list = &((s_hs_object_list_header *)g_object_list_headers->data)[list_index & 0xffff];
                list->reference_count++;
            }
        }
        short index = *global_index;
        hs_global_refresh_external(index);
        long index_long = index;
        long slot = (index_long & 0x8000) ? (index_long & 0x7fff) : (index_long & 0x7fff) + 0x41d;
        hs_thread_return_value(thread_index, ((s_hs_global_value *)g_hs_global_values->data)[slot].value.d);
    }
}

extern s_hs_builtin_signature const g_hs_assignment_signature = { _hs_type_passthrough, 2, hs_evaluate_set_variable_from_expression, g_hs_usage_variable_expression, 0, { 0 } };

extern long g_loaded_scenario_datum;
long record_pool_allocate_at_index(s_record_pool *data, long index);

// The scheduler starts empty on a distributed client (mode 4) or when no scenario is loaded.
// Otherwise one thread evaluates the globals in order before scripts of types 0, 1 and 2 get threads.
// @retail 0x2090a0
void hs_scheduler_map_begin(void)
{
    g_hs_threads->valid = true;
    record_pool_release_all(g_hs_threads);
    g_hs_scheduler_active = true;
    g_hs_running_thread_index = NONE;
    if (g_loaded_scenario_datum != NONE && g_current_game_options->mode != 4)
    {
        byte *scenario = (byte *)g_scenario;
        long thread_index = hs_thread_allocate(NONE, 1);
        s_hs_thread *thread = hs_thread_get(thread_index);
        for (long i = 0; i < *(long *)(scenario + 0x1c0); i++)
        {
            byte *global = *(byte **)((byte *)g_scenario + 0x1c4) + i * 0x28;
            long slot = (i & 0x8000) ? (i & 0x7fff) : (i & 0x7fff) + 0x41d;
            long value_index = record_pool_allocate_at_index(g_hs_global_values, slot);
            s_hs_global_value *value = &((s_hs_global_value *)g_hs_global_values->data)[value_index & 0xffff];
            thread->script_index = NONE;
            thread->frame->size = 0;
            long *result = (long *)&value->value;
            // The extra reference preserves the original's code.
            long *const &kept = result;
            hs_thread_evaluate_expression(thread_index, kept, *(long *)(global + 0x24));
            if (thread->flags & 1)
            {
                // Only initializers that push a call frame add a reference to an object list here.
                hs_thread_run(thread_index);
                s_record_pool *values = g_hs_global_values;
                if (*(short *)(global + 0x20) == _hs_type_object_list)
                {
                    hs_global_refresh_external((short)i);
                    long index = (short)i;
                    long value_slot = (index & 0x8000) ? (index & 0x7fff) : (index & 0x7fff) + 0x41d;
                    long list_index = ((s_hs_global_value *)values->data)[value_slot].value.d;
                    if (list_index != NONE)
                    {
                        s_hs_object_list_header *list = &((s_hs_object_list_header *)g_object_list_headers->data)[list_index & 0xffff];
                        list->reference_count++;
                    }
                }
            }
            hs_global_commit_value((short)i);
        }
        record_pool_release(g_hs_threads, thread_index);
        for (long i = 0; i < *(long *)(scenario + 0x1b8); i++)
        {
            s_hs_script const *script = &((s_hs_scenario_view *)scenario)->scripts[i];
            if (script->type == 0 || script->type == 1 || script->type == 2)
                hs_thread_allocate(i, 0);
        }
    }
}


void hs_scheduler_map_end(void);

// A constant or global returns its value immediately. A call can sleep and returns NONE here
// even if it finishes on its first run. The option flag enables verbose evaluation.
// @retail 0x2093d0
long __stdcall hs_start_expression_thread(long expression_index, bool option)
{
    long result = NONE;
    if (expression_index != NONE)
    {
        bool initialized = false;
        if (!g_hs_scheduler_active)
        {
            hs_scheduler_map_begin();
            initialized = true;
        }
        if (g_hs_scheduler_active)
        {
            long thread_index = hs_thread_allocate(NONE, 2);
            if (thread_index != NONE)
            {
                s_hs_thread *thread = hs_thread_get(thread_index);
                if (option)
                    thread->flags |= 4;
                else
                    thread->flags &= ~4;
                hs_thread_evaluate_expression(thread_index, &thread->result, expression_index);
                if (thread->flags & 1)
                    hs_thread_run(thread_index);
                else
                    result = thread->result;
            }
        }
        if (initialized)
            hs_scheduler_map_end();
    }
    return result;
}


typedef void (__stdcall *t_script_value_formatter)(long, long, char *, long);
void __stdcall hs_boolean_format(long unused, bool value, char *buffer, long maximum_count);
void __stdcall hs_real_format(long unused, long value, char *buffer, long maximum_count);
void __stdcall hs_short_integer_format(long unused, short value, char *buffer, long maximum_count);
void __stdcall hs_long_integer_format(long unused, long value, char *buffer, long maximum_count);
void __stdcall hs_string_format(long unused, char const *value, char *buffer, long maximum_count);
void __stdcall hs_enum_format(short table_index, short name_index, char *buffer, long maximum_count);

// A null entry means verbose evaluation skips formatting for that script type.
extern t_script_value_formatter const g_hs_value_formatters_table[62] =
{
    0, 0, 0, 0, 0,
    (t_script_value_formatter)hs_boolean_format,
    (t_script_value_formatter)hs_real_format,
    (t_script_value_formatter)hs_short_integer_format,
    (t_script_value_formatter)hs_long_integer_format,
    (t_script_value_formatter)hs_string_format,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0,
    (t_script_value_formatter)hs_enum_format,
    (t_script_value_formatter)hs_enum_format,
    (t_script_value_formatter)hs_enum_format,
    (t_script_value_formatter)hs_enum_format,
    (t_script_value_formatter)hs_enum_format,
    (t_script_value_formatter)hs_enum_format,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
};

// The expression runs even when verbose output is off. A verbose thread formats supported
// values in a local buffer and discards the text.
// @retail 0x208e10
void __stdcall hs_evaluate_verbose_expression(short function_index, long thread_index, bool initialize)
{
    typedef void (__stdcall *t_local_formatter)(short, long, char *, long);
    char buffer[1024];
    s_hs_thread *thread = hs_thread_get(thread_index);
    long *value = hs_frame_allocate_value(thread_index);
    if (initialize)
    {
        s_hs_expression *expression = hs_expression_get(thread->frame->expression_index);
        s_hs_expression *name = hs_expression_get(expression->value);
        hs_thread_evaluate_expression(thread_index, value, *(long *)((byte *)name + 8));
    }
    else
    {
        s_hs_expression *expression = hs_expression_get(thread->frame->expression_index);
        s_hs_expression *name = hs_expression_get(expression->value);
        s_hs_expression *argument = hs_expression_get(*(long *)((byte *)name + 8));
        if ((thread->flags & 4) && g_hs_value_formatters_table[argument->type])
            ((t_local_formatter)g_hs_value_formatters_table[argument->type])(argument->type, *value, buffer, sizeof(buffer));
        hs_thread_return_value(thread_index, 0);
    }
}

extern s_hs_builtin_signature const g_hs_verbose_expression_signature = { _hs_type_void, 2, hs_evaluate_verbose_expression, g_hs_usage_expression, 0, { 0 } };


extern s_record_pool *g_object_list_references;
bool object_list_erase_reference(long list_index, long object_index);
void reference_list_free(s_record_pool *pool, long index);

// Bit 28, set by hs_global_commit_value, tells the interpreter to check globals for the deleted
// object. Direct references become NONE. Each list global drops the first matching entry.
// If that empties the list, the interpreter frees it and sets the global to NONE.
// @retail 0x2095e0
void __stdcall hs_on_object_deleted(long object_index)
{
    byte *object = *(byte **)(g_object_headers->data + (object_index & 0xffff) * 12 + 8);
    if ((bool)((*(dword *)(object + 4) >> 28) & 1))
    {
        struct
        {
            s_hs_global_value *value;
            s_record_pool_iterator iterator;
        } globals;
        globals.iterator.data = g_hs_global_values;
        globals.iterator.index = NONE;
        while ((globals.value = (s_hs_global_value *)data_iterator_next_inlined(&globals.iterator)) != NULL)
        {
            bool external = (short)globals.iterator.datum_index < 0x41d;
            long index = globals.iterator.datum_index;
            if (!external)
                index -= 0x41d;
            short global_index = (index & 0x7fff) | (external ? 0x8000 : 0);
            short type = (global_index & 0x8000) ? g_hs_builtin_global_lookup_table[global_index & 0x7fff]->type :
                ((s_hs_scenario_view *)g_scenario)->globals[global_index & 0x7fff].type;
            if (type >= _hs_type_object && type <= _hs_type_scenery)
            {
                hs_global_refresh_external(global_index);
                long index_long = global_index;
                long slot = (index_long & 0x8000) ? (index_long & 0x7fff) : (index_long & 0x7fff) + 0x41d;
                if (((s_hs_global_value *)globals.iterator.data->data)[slot].value.d == (dword)object_index)
                {
                    globals.value->value.d = NONE;
                    hs_global_commit_value(global_index);
                }
            }
            else if (type == _hs_type_object_list)
            {
                hs_global_refresh_external(global_index);
                long index_long = global_index;
                long slot = (index_long & 0x8000) ? (index_long & 0x7fff) : (index_long & 0x7fff) + 0x41d;
                long list_index = ((s_hs_global_value *)globals.iterator.data->data)[slot].value.d;
                if (object_list_erase_reference(list_index, object_index))
                {
                    if (list_index != NONE)
                    {
                        byte *list = g_object_list_headers->data + (list_index & 0xffff) * 12;
                        if (*(short *)(list + 6) != 0)
                            continue;
                        reference_list_free(g_object_list_references, *(long *)(list + 8));
                        record_pool_release(g_object_list_headers, list_index);
                    }
                    globals.value->value.d = NONE;
                    hs_global_commit_value(global_index);
                }
            }
        }
    }
}

/* These signatures supply entries in g_hs_functions_table. The functions that discard inputs
   still evaluate their arguments for side effects. The no-operation functions skip them. */
void __stdcall hs_definition_predict_resources(short function_index, long thread_index, bool initialize);
void __stdcall hs_evaluate_no_operation(short function_index, long thread_index, bool initialize);
void __stdcall hs_evaluate_discard_evaluated_inputs(short function_index, long thread_index, bool initialize);
extern s_hs_builtin_signature const g_hs_conditional_pairs_signature = { _hs_type_passthrough, 2, NULL, g_hs_usage_cond_clauses, 0 };
extern s_hs_builtin_signature const g_hs_discard_object_integer_signature = { _hs_type_void, 0, hs_evaluate_discard_evaluated_inputs, NULL, 2, { _hs_type_object, _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_preload_definition_alias_signature = { _hs_type_void, 0, hs_definition_predict_resources, NULL, 1, { _hs_type_object_definition } };
extern s_hs_builtin_signature const g_hs_no_operation_116_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_120_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_121_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_122_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_130_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_131_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_string, _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_132_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_133_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_134_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_135_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_147_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_148_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_149_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_150_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 4, { _hs_type_boolean, _hs_type_boolean, _hs_type_boolean, _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_151_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_152_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_153_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_154_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 4, { _hs_type_real, _hs_type_string, _hs_type_real, _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_155_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_156_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 4, { _hs_type_real, _hs_type_string, _hs_type_real, _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_157_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_158_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_real, _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_159_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_160_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 5, { _hs_type_real, _hs_type_string, _hs_type_real, _hs_type_real, _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_161_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_162_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 3, { _hs_type_real, _hs_type_real, _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_163_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_164_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_165_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_166_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_167_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_168_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_169_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_170_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_171_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_172_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_173_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_174_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_175_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_176_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_177_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_178_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_179_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_180_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 4, { _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_181_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 4, { _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_182_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 4, { _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_183_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_191_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_246_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string_id } };
extern s_hs_builtin_signature const g_hs_no_operation_270_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_271_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_272_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_273_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_274_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_275_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_short_integer, _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_276_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_277_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_282_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_283_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_discard_inputs_300_signature = { _hs_type_void, 0, hs_evaluate_discard_evaluated_inputs, NULL, 1, { _hs_type_ai } };
extern s_hs_builtin_signature const g_hs_no_operation_301_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_discard_inputs_319_signature = { _hs_type_void, 0, hs_evaluate_discard_evaluated_inputs, NULL, 2, { _hs_type_ai, _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_320_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_discard_inputs_323_signature = { _hs_type_void, 0, hs_evaluate_discard_evaluated_inputs, NULL, 2, { _hs_type_ai, _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_338_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_357_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_457_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_object } };
extern s_hs_builtin_signature const g_hs_no_operation_458_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_463_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_464_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_465_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_466_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_467_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_506_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_long_integer, _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_507_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_511_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_512_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_513_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_514_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 3, { _hs_type_short_integer, _hs_type_long_integer, _hs_type_short_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_515_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 5, { _hs_type_short_integer, _hs_type_long_integer, _hs_type_short_integer, _hs_type_long_integer, _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_516_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_517_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_short_integer, _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_518_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_short_integer, _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_519_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_520_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_521_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_522_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_523_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_524_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_525_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_game_difficulty } };
extern s_hs_builtin_signature const g_hs_no_operation_526_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_527_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_528_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_529_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_531_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_532_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_533_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_534_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_535_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_536_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_537_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_538_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_539_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_540_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_541_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_542_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_543_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_544_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_545_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_546_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_547_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_548_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_string, _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_549_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_550_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_551_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string_id } };
extern s_hs_builtin_signature const g_hs_no_operation_564_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_565_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_572_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_573_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_574_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_string, _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_575_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_578_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_discard_inputs_579_signature = { _hs_type_void, 0, hs_evaluate_discard_evaluated_inputs, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_580_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_581_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_582_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_583_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_584_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_594_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 8, { _hs_type_string, _hs_type_string, _hs_type_long_integer, _hs_type_long_integer, _hs_type_long_integer, _hs_type_real, _hs_type_real, _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_611_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_612_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_string, _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_613_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_string, _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_614_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_string, _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_618_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_long_integer, _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_644_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_645_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_646_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_647_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_648_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_649_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_650_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_656_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_657_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_658_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_659_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_660_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_661_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_662_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_663_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_673_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_674_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_675_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_676_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_677_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_678_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_679_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_680_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_681_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_682_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_683_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_684_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_685_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 3, { _hs_type_long_integer, _hs_type_real, _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_686_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 5, { _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_687_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_688_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_real, _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_689_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 3, { _hs_type_real, _hs_type_real, _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_690_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 4, { _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_691_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 5, { _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_692_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 6, { _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_693_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 4, { _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_694_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 4, { _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_695_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 4, { _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_696_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 4, { _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_697_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 4, { _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_698_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 4, { _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_699_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 4, { _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_700_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 4, { _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_701_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_702_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_703_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_discard_three_reals_signature = { _hs_type_void, 0, hs_evaluate_discard_evaluated_inputs, NULL, 3, { _hs_type_real, _hs_type_real, _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_720_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 6, { _hs_type_string, _hs_type_short_integer, _hs_type_short_integer, _hs_type_boolean, _hs_type_boolean, _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_721_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_discard_long_signature = { _hs_type_void, 0, hs_evaluate_discard_evaluated_inputs, NULL, 1, { _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_724_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_725_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_short_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_728_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_short_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_730_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_731_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_732_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_733_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_734_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_735_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_736_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_737_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_738_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_739_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_740_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_741_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_short_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_742_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_short_integer, _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_743_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_short_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_744_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_short_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_745_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_746_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_747_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_short_integer, _hs_type_short_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_748_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 4, { _hs_type_short_integer, _hs_type_string, _hs_type_string, _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_749_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_short_integer, _hs_type_short_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_754_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_755_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_756_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_757_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_758_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_759_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_760_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_761_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_762_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_763_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_764_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_765_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_766_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_short_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_767_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_768_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_769_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_770_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_771_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_772_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_long_integer, _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_773_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_774_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_string, _hs_type_network_event } };
extern s_hs_builtin_signature const g_hs_no_operation_775_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_string, _hs_type_network_event } };
extern s_hs_builtin_signature const g_hs_no_operation_776_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_777_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_778_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_discard_real_signature = { _hs_type_void, 0, hs_evaluate_discard_evaluated_inputs, NULL, 1, { _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_783_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_long_integer, _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_784_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_785_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_786_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_787_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_788_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_789_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_790_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_791_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_792_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_793_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_794_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_795_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_796_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_797_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_798_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_799_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_800_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_801_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_string, _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_802_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_string, _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_803_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_804_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_805_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_806_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_807_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_808_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 5, { _hs_type_long_integer, _hs_type_short_integer, _hs_type_short_integer, _hs_type_short_integer, _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_809_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 6, { _hs_type_long_integer, _hs_type_short_integer, _hs_type_short_integer, _hs_type_short_integer, _hs_type_long_integer, _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_810_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_811_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_812_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_813_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_814_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_815_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_816_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_817_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_818_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_819_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_string, _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_820_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_string, _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_821_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_822_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_823_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_824_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_825_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_string, _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_826_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_827_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_828_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_829_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_830_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_831_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_832_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_string, _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_833_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_834_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_835_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_837_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_long_integer, _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_838_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_839_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_long_integer, _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_840_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_841_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_842_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_843_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 3, { _hs_type_long_integer, _hs_type_long_integer, _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_844_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_long_integer, _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_845_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 4, { _hs_type_long_integer, _hs_type_long_integer, _hs_type_long_integer, _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_846_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_868_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_872_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_903_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_short_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_904_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_short_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_905_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_short_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_909_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };

/* The last function in the table stores just its three parameter types, keeping its
   definition at 20 bytes with the same field offsets as the other signatures. */
struct s_hs_three_parameter_function
{
	short return_type;
	word flags;
	hs_evaluate_proc evaluate;
	void const *parse;
	short parameter_count;
	short parameter_types[3];
};
typedef char assert_hs_three_parameter_storage[
	(sizeof(s_hs_three_parameter_function) == 20 &&
	 offsetof(s_hs_three_parameter_function, parameter_types) == offsetof(s_hs_builtin_signature, parameter_types)) ? 1 : -1];

extern s_hs_three_parameter_function const g_hs_no_operation_910_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 3, { _hs_type_long_integer, _hs_type_long_integer, _hs_type_string } };
