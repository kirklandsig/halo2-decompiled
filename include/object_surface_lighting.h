/* The walk over the units attached to a unit, and to the units its model variant created. */
#ifndef OBJECT_SURFACE_LIGHTING_H
#define OBJECT_SURFACE_LIGHTING_H

#include "base_definitions.h"

/* The state of a walk: root is the object it began at and current the one whose children it is at. A step
   fills in child_index, the child's parent (child_value) and the seat it is in (child_short). */
struct s_object_child_iterator
{
	long root;
	long current;
	long next;
	long child_value;
	long child_index;
	short child_short;
};

void unit_rider_iterator_begin(s_object_child_iterator *iterator, long object_index);
bool unit_rider_iterator_next(s_object_child_iterator *iterator);

union vector3f;
struct s_effect_color_query;
union point3f;
struct s_lighting_record;
struct s_cluster_query;
struct color3f;

void __fastcall unit_set_aim_and_look(long object_index, vector3f *vector);

/* Clears the last parent, seat, player and actor slot received in unit updates. */
void __stdcall unit_clear_replicated_assignments(long object_index);

/* Sets the fraction of battery used directly. */
void __fastcall unit_update_weapon_ammunition(long object_index, long a, long b, real value, long slot);

/* Clears the sound of the unit's animation state if it is the one given. Called when that sound stops. */
void __fastcall unit_animation_clear_sound_trigger(long object_index, long sound_tag_index);

/* Boost strength rises from 0 to 1 over the rise time. */
real __fastcall unit_get_boost_fraction(long object_index);

/* Returns how lately the unit's other hand fired: 1 right after a shot, falling to 0 in 0.3 seconds. */
real __fastcall unit_weapon_get_barrel_blend(long object_index, long child_index);

/* Traces 10 units down unless flag 1 selects five rays or, without flag 1, flag 4 selects
   supplied_direction. value allows object hits except on object_index. */
long __stdcall surface_lighting_trace_rays(
	long flags, long object_index, bool value, s_effect_color_query *query, long supplied_direction,
	point3f const *point);

long __fastcall surface_lighting_sample_collision(void *source, s_effect_color_query *query);

/* Samples lighting at the object's center. */
long __fastcall object_lighting_sample_environment(long object_index, bool value, s_effect_color_query *query);

/* Builds two lights, ambient color and shadow direction and strength from the surface sample. */
void __fastcall object_lighting_build_record(
	long type, s_effect_color_query const *query, long flag, s_lighting_record *record);

/* Gives the lightmap color at a collision, or black. It always returns false, so its caller, the creation
   of decals, never uses the color. */
bool __stdcall lightmap_get_collision_color(s_cluster_query const *query, color3f *out);

extern real g_object_lighting_steepness_limit;
extern real g_object_lighting_fill_turn_degrees;

#endif
