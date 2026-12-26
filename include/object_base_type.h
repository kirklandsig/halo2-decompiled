/* The operations shared by all object types. */

#ifndef OBJECT_BASE_TYPE_H
#define OBJECT_BASE_TYPE_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "real_math_types.h"

enum
{
	k_scenario_object_name_count = 0x280,
	k_object_tint_array_count = 2, // base and current colors
	_placement_source_created_in_game = 2
};

/* what each cluster that an object is in keeps about it */
struct s_object_cluster_record
{
	short type;
	word flags;
	point3f center;
	real radius;
};
CHECK_SIZE(s_object_cluster_record, 0x14);

// The garbage list counts only active members. The identifier counter also advances
// when a named scenario placement is replaced during play.
struct s_object_globals
{
	byte structure_loaded;
	byte garbage_collection_requested;
	byte force_garbage_collection;
	byte updating;
	short active_garbage_count;
	short unknown06;
	long first_garbage_index;
	long unknown0c;
	long unknown10;
	long last_loud_shot_time;
	long last_identifier;
	point3f ambient_color;
	byte unknown28[0x70 - 0x28];
	real function_values[4];
	byte holds_final_pose;
	byte filters_sound_curves;
	byte weapon_output_disabled;
	byte unknown83;
};
CHECK_SIZE(s_object_globals, 0x84);
CHECK_OFFSET(s_object_globals, structure_loaded, 0x0);
CHECK_OFFSET(s_object_globals, garbage_collection_requested, 0x1);
CHECK_OFFSET(s_object_globals, force_garbage_collection, 0x2);
CHECK_OFFSET(s_object_globals, updating, 0x3);
CHECK_OFFSET(s_object_globals, active_garbage_count, 0x4);
CHECK_OFFSET(s_object_globals, first_garbage_index, 0x8);
CHECK_OFFSET(s_object_globals, unknown0c, 0xc);
CHECK_OFFSET(s_object_globals, unknown10, 0x10);
CHECK_OFFSET(s_object_globals, last_loud_shot_time, 0x14);
CHECK_OFFSET(s_object_globals, last_identifier, 0x18);
CHECK_OFFSET(s_object_globals, ambient_color, 0x1c);
CHECK_OFFSET(s_object_globals, function_values, 0x70);
CHECK_OFFSET(s_object_globals, holds_final_pose, 0x80);
CHECK_OFFSET(s_object_globals, filters_sound_curves, 0x81);
CHECK_OFFSET(s_object_globals, weapon_output_disabled, 0x82);

struct s_object_base_type_definition;

/* Returns the object that has a scenario object name at present, or NONE. There are at most 640 names. */
long __fastcall object_from_scenario_name(short index);

/* Stores the network entity of an object and tells the object's type of it. */
void __fastcall object_attach_simulation_entity(long object_index, long entity_index);

/* Tells every object that a player is being removed, so that it can drop its references. */
void __fastcall objects_notify_player_removed(long player_index);

/* Puts an object on the garbage list or takes it off. */
void __fastcall object_garbage_update(long object_index, bool add, long delay_ticks);

/* Takes the tints selected by color_mask from colors. */
void __stdcall object_choose_tint_colors(long object_index, dword color_mask, color3f const *colors);

/* Returns the value of an object's named function, or 0 when the function is off. */
real __stdcall object_get_function_value_or_zero(long object_index, long name);

/* Returns the scale of an object's attachment: the value of the attachment's function, 1 when it names
   none. Bit 9 of the definition's flags multiplies it by the scale of the object. */
real __fastcall object_attachment_get_scale(long object_index, long attachment_index);

/* For each tint, the last blend replaces the base color, then all scale factors multiply the result.
   Returns true if at least one tint was evaluated, even if its color stayed the same. */
bool __stdcall object_update_tint_colors(long object_index);

extern s_object_globals *g_object_globals;
extern long *g_object_indices_by_name;
extern s_object_base_type_definition g_object_type_base;

#endif
