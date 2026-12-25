/* Global materials determine which sounds and effects play when objects touch a surface. */

#ifndef MATERIAL_IMPACT_RESPONSE_H
#define MATERIAL_IMPACT_RESPONSE_H

#include "base_definitions.h"

struct s_globals_element;
class c_surface_material_index;
union point3f;
union vector3f;
struct s_location;

real __fastcall player_control_get_look_pitch(void);

/* A missing key gives the same null result as an invalid material index. */
s_globals_element *__fastcall global_material_get_by_key(long key);

s_globals_element *__fastcall global_material_get_by_index(c_surface_material_index index);

/* Each output pair holds a sound and an effect, with NONE for missing tags. */
void __fastcall material_effects_select_tags(
	long tag_index, bool ignore_distance, point3f const *point, c_surface_material_index element_index,
	c_surface_material_index entry_element_index, long index, long variant, long *first_value04,
	long *second_value04, long *first_value, long *second_value, long *first_value0c,
	long *second_value0c);

/* Sounds and effects share a point 0.01 world units off the surface along its normal. The effect_value
   argument points to the direction of impact. The scale applies only to the sounds. */
void __fastcall material_effects_play(
	long tag_index, long object_index, long index, long variant,
	c_surface_material_index entry_element_index, point3f const *point, vector3f const *forward,
	long effect_value, s_location const *location, real scale);

/* A biped uses its alternate material when its body is depleted. Other objects and bipeds without a
   material use the first model entry, or NONE if there is no entry. */
short *__fastcall object_resolve_damage_material(long object_index, short *material_type);

#endif
