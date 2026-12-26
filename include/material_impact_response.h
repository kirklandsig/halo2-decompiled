/* Global materials select sounds and effects for surface contacts and supply damage materials. Scripts also
   query the first local player's look angle here. */

#ifndef MATERIAL_IMPACT_RESPONSE_H
#define MATERIAL_IMPACT_RESPONSE_H

#include "base_definitions.h"

struct s_globals_element;
class c_surface_material_index;
union point3f;
union vector3f;
struct s_location;

/* Returns pitch in radians above the horizontal, or zero if the first local player or their unit is absent. */
real __fastcall player_control_get_look_pitch(void);

/* A missing key gives the same null result as an invalid material index. */
s_globals_element *__fastcall global_material_get_by_key(long key);

s_globals_element *__fastcall global_material_get_by_index(c_surface_material_index index);

/* Selects sounds and effects independently, trying the supplied tag before the source material. A variant of
   NONE skips extra tags from the hit material. Each output is optional. Missing tags give NONE, as do distant
   events unless ignore_distance is set. */
void __fastcall material_effects_select_tags(
	long tag_index, bool ignore_distance, point3f const *point,
	c_surface_material_index source_material_index, c_surface_material_index hit_material_index,
	long event_index, long variant, long *primary_sound_tag_index, long *primary_effect_tag_index,
	long *material_sound_tag_index, long *material_effect_tag_index,
	long *secondary_sound_tag_index, long *secondary_effect_tag_index);

/* Sounds and effects share a point 0.01 world units off the surface along its normal. The impact_direction
   argument points to the direction of impact. The scale applies only to the sounds. */
void __fastcall material_effects_play(
	long tag_index, long object_index, long event_index, long variant,
	c_surface_material_index hit_material_index, point3f const *point, vector3f const *surface_normal,
	long impact_direction, s_location const *location, real sound_scale);

/* Writes the living or dead biped material, falling back to the first model damage record. Writes
   g_surface_material_none if neither supplies a material. Returns material_index. */
short *__fastcall object_resolve_damage_material(long object_index, short *material_index);

#endif
