/* Every object type shares the scenario name table, cleanup list, script settings and tint functions.
   The base type, g_object_type_base, comes first in each type's type_hierarchy and supplies function
   values. A function value is a named number that drives effects, colors or sounds.
   The cluster records and the iterator below let collision tests visit the objects in a cluster,
   a region of the map. Such a walk starts with cluster_first_collidable_object in object_transforms.h. */

#ifndef OBJECT_BASE_TYPE_H
#define OBJECT_BASE_TYPE_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "real_math_types.h"

enum
{
	k_scenario_object_name_count = 0x280,
	k_object_tint_array_count = 2,  /* base and current colors */
	k_object_global_function_count = 4,
	_placement_source_created_in_game = 2
};

/* What each link from a cluster to an object stores: the object kind as a short, the collision flags and the
   world bounding sphere.
   Cluster walks read the low byte of the kind through s_object_cluster_reference. */
struct s_object_cluster_record
{
	short type;
	word flags;  /* zero in the noncolliding partition */
	point3f center;
	real radius;
};
CHECK_SIZE(s_object_cluster_record, 0x14);

/* Collision tests use only the low byte of the type in s_object_cluster_record. */
struct s_object_cluster_reference
{
	byte type;
	byte type_high;
	word flags;
	point3f center;
	real radius;
};

CHECK_SIZE(s_object_cluster_reference, sizeof(s_object_cluster_record));
CHECK_OFFSET(s_object_cluster_reference, flags, 2);

/* A walk over the objects of one cluster. next is the index of the link to visit next. */
struct s_object_cluster_iterator
{
	long next;
};

/* The object system keeps these counters and script controls in game state.
   The garbage count includes only active list members. */
struct s_object_globals
{
	byte structure_loaded;  /* a BSP (one section of the level) is loaded and objects can enter its clusters */
	byte garbage_collection_requested;
	byte force_garbage_collection;
	byte updating;  /* set during each object update pass */
	short active_garbage_count;
	short unknown06;
	long first_garbage_index;  /* NONE for an empty list */
	/* Both values start at zero each map and are never read. */
	long unknown0c;
	long unknown10;
	long last_loud_shot_time;  /* game tick, zero at map start */
	long last_identifier;  /* incremented for each new runtime placement ID */
	/* These two fields are one s_lighting_record, the shared lighting that scripts set.
	   SCRIPTED_LIGHTING_GET in object_drawing_state.h gives the whole record. */
	point3f ambient_color;
	byte scripted_lighting_tail[0x70 - 0x28];
	real function_values[k_object_global_function_count];  /* scripts set each value in [0, 1] */
	bool holds_final_pose;  /* holds the last pose of a scripted animation */
	byte filters_sound_curves;  /* filter sound curves during scripted animation */
	byte weapon_output_disabled;  /* suppresses the weapon's shot or charge output without changing its charge */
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

/* The base object supplies its callbacks as a pointer array in object_base_type.cpp. */
struct s_object_base_type_definition;

extern s_object_globals *g_object_globals;
extern long *g_object_indices_by_name;
extern s_object_base_type_definition g_object_type_base;

/* Returns the object currently bearing this scenario name, or NONE for an unclaimed name or an index
   outside [0, k_scenario_object_name_count). */
long __fastcall object_from_scenario_name(short name_index);

/* Stores the network entity of an object and tells the object's type of it. */
void __fastcall object_attach_simulation_entity(long object_index, long entity_index);

/* Tells every object that a player is being removed, so that it can drop its references. */
void __fastcall objects_notify_player_removed(long player_index);

/* Puts an object on the garbage list, whose members cleanup may delete, or takes it off. Adding postpones
   cleanup until at least delay_ticks from now. Exempt objects get the deadline without joining the list.
   Removing ignores the delay. */
void __fastcall object_garbage_update(long object_index, bool add, long delay_ticks);

/* Chooses the tint colors of an object. Tint i takes colors[i] when bit i of color_mask is set. Otherwise the
   position and tint index select a weighted range allowed by the model variant and a color within it. The
   fallback is white. Stores each component clamped to [0, 1] in both the base and current tints. */
void __stdcall object_choose_tint_colors(long object_index, dword color_mask, color3f const *colors);

/* Returns the value of an object's named function, or 0 when the function is off. */
real __stdcall object_get_function_value_or_zero(long object_index, long name);

/* attachment_index selects an entry in the object's definition, such as a lens flare or sprite beam.
   Returns the attachment's function value, or 1 if it names no function. Bit 9 of the definition's flags
   multiplies the result by the object's scale. */
real __fastcall object_attachment_get_scale(long object_index, long attachment_index);

/* Computes the object's current tint colors and returns true if it evaluates at least one tint.
   A color can stay the same. Each tint starts at its base color. The last blend in the definition
   replaces that color, then all scale factors multiply the result. */
bool __stdcall object_update_tint_colors(long object_index);

#endif
