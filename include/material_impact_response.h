/* Global materials select sounds and effects for surface contacts and supply damage materials. Scripts also
   query the first local player's look angle here. */

#ifndef MATERIAL_IMPACT_RESPONSE_H
#define MATERIAL_IMPACT_RESPONSE_H

#include "base_definitions.h"
#include "tag_links.h"

/* Impact speed and slip select these events. Sliding and rolling share the rolling sound. */
enum
{
	_material_effect_impact_size_0 = 10,
	_material_effect_impact_size_1 = 11,
	_material_effect_impact_size_2 = 12,
	_material_effect_sliding = 13,
	_material_effect_rolling = 14
};

enum { _material_sound_variant_melee = 5, k_material_variant_count = 7 };

// Each global material has its own variants and can refer to a table of responses to other materials.
struct s_global_material
{
	long key;
	byte unknown04[4];
	short parent_index;
	byte unknown0a[6];
	long armor_group;
	long armor_group_b;
	byte unknown18[4];
	real friction;
	real restitution;
	byte unknown24[0x34 - 0x24];
	long breakable_surface_tag_index;  /* NONE for a material without a breakable surface. */
	s_tag_reference sound_variants[k_material_variant_count];
	s_tag_reference effect_variants[k_material_variant_count];
	byte unknowna8[4];
	s_tag_reference material_effects;
};
CHECK_SIZE(s_global_material, 0xb4);
CHECK_OFFSET(s_global_material, parent_index, 8);
CHECK_OFFSET(s_global_material, armor_group, 0x10);
CHECK_OFFSET(s_global_material, armor_group_b, 0x14);
CHECK_OFFSET(s_global_material, friction, 0x1c);
CHECK_OFFSET(s_global_material, restitution, 0x20);
CHECK_OFFSET(s_global_material, breakable_surface_tag_index, 0x34);
CHECK_OFFSET(s_global_material, sound_variants, 0x38);
CHECK_OFFSET(s_global_material, effect_variants, 0x70);
CHECK_OFFSET(s_global_material, material_effects, 0xac);

class c_surface_material_index;
union point3f;
union vector3f;
struct s_location;

/* Returns pitch in radians above the horizontal, or zero if the first local player or their unit is absent. */
real __fastcall player_control_get_look_pitch(void);

/* Both lookups use the material table in the globals tag. The first matching key wins.
   A missing key or an index outside the table gives NULL. */
s_global_material *__fastcall global_material_get_by_key(long key);

s_global_material *__fastcall global_material_get_by_index(c_surface_material_index index);

/* Selects sounds and effects independently. Tries the supplied tag unless it is NONE, then the source
   material and its parents. Each lookup tries the hit material and its parents. Extra tags come from the
   hit material itself. variant selects a slot from 0 to 6, or NONE to skip them. Sliding and rolling use
   fixed slots when enabled. Each output is optional. Missing tags give NONE, as do events beyond every
   local camera's range unless ignore_distance is set. */
void __fastcall material_effects_select_tags(
	long tag_index, bool ignore_distance, point3f const *point,
	c_surface_material_index source_material_index, c_surface_material_index hit_material_index,
	long event_index, long variant, long *primary_sound_tag_index, long *primary_effect_tag_index,
	long *material_sound_tag_index, long *material_effect_tag_index,
	long *secondary_sound_tag_index, long *secondary_effect_tag_index);

/* Uses only the supplied response tag, with the distance check enabled. Sounds and effects start 0.01
   world units off the surface along its normal. impact_direction holds the address of a vector3f.
   object_index and sound_scale apply only to the sounds. */
void __fastcall material_effects_play(
	long tag_index, long object_index, long event_index, long variant,
	c_surface_material_index hit_material_index, point3f const *point, vector3f const *surface_normal,
	long impact_direction, s_location const *location, real sound_scale);

/* Writes the living or dead biped material, falling back to the first model damage record. Writes
   g_surface_material_none if neither supplies a material. Returns material_index. */
short *__fastcall object_resolve_damage_material(long object_index, short *material_index);

#endif
