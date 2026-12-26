/* Lights objects from the level's baked lighting. The same file has the walk over the units attached to a unit and
   to the units its model variant created, and a few small functions for units. */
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
struct s_light_sample;
union point3f;
struct s_lighting_record;
struct s_collision_test_result;
struct color3f;

/* Turns the aim and the look of a unit the same way. */
void __fastcall unit_set_aim_and_look(long object_index, vector3f *vector);

/* Clears the last parent, seat, player and actor slot received in unit updates. */
void __stdcall unit_clear_replicated_assignments(long object_index);

/* Sets the ammunition of a unit's weapon: the fraction of its battery that is used, and the loaded and the other
   rounds of its first magazine. */
void __fastcall unit_update_weapon_ammunition(
	long object_index, long loaded_rounds, long reserve_rounds, real battery_used, long slot);

/* Clears the sound of the unit's animation state if it is the one given. Called when that sound stops. */
void __fastcall unit_animation_clear_sound_trigger(long object_index, long sound_tag_index);

/* Boost strength rises from 0 to 1 over the rise time. */
real __fastcall unit_get_boost_fraction(long object_index);

/* Returns how lately the unit's other hand fired: 1 right after a shot, falling to 0 in 0.3 seconds. */
real __fastcall unit_weapon_get_barrel_blend(long object_index, long weapon_index);

enum
{
	k_light_sample_several_rays_flag = 1,  /* five rays: 10 units to each side and 40 down */
	k_light_sample_waits_for_bitmaps_flag = 2,  /* until they are loaded in full size */
	k_light_sample_supplied_direction_flag = 4,

	/* The bits that ask for several rays, in the flags of an object and in those of its definition */
	_object_takes_several_light_samples_bit = 13,
	_object_definition_takes_several_light_samples_bit = 1,
};

enum e_light_sample_result
{
	_light_sample_taken = 0,
	_light_sample_not_loaded = 1,  /* the colors of the surface are not in memory */
	_light_sample_without_surface = 2,
	_light_sample_from_small_bitmap = 3,  /* the lightmap is not loaded in full size yet */
};

/* Samples the light on the surface that a ray from the point hits: 10 units straight down, unless a flag
   chooses other rays. With hits_objects set the ray stops at objects too, except object_index. */
long __stdcall surface_lighting_trace_rays(
	long flags, long object_index, bool hits_objects, s_light_sample *sample, long supplied_direction,
	point3f const *point);

/* Samples the light at the point of a collision. */
long __fastcall surface_lighting_sample_collision(void *source, s_light_sample *sample);

/* Samples the light at the object's center. Returns 0 on failure. */
long __fastcall object_lighting_sample_environment(long object_index, bool hits_objects, s_light_sample *sample);

/* Turns a light sample into the ambient color, the two lights and the shadow that an object is drawn with.
   takes_several_samples has no effect. */
void __fastcall object_lighting_build_record(
	long type, s_light_sample const *sample, long takes_several_samples, s_lighting_record *record);

/* Gives the lightmap color at a collision, or black. It always returns false, so its caller, the creation
   of decals, never uses the color. */
bool __stdcall lightmap_get_collision_color(s_collision_test_result const *hit, color3f *out);

extern real g_object_lighting_steepness_limit;
extern real g_object_lighting_fill_turn_degrees;

#endif
