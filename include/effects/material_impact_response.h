/* Global materials say what surfaces are made of. They select the sounds and effects of a contact, and the damage
   table looks up their armor. material_effects_play plays a contact. */

#ifndef MATERIAL_IMPACT_RESPONSE_H
#define MATERIAL_IMPACT_RESPONSE_H

#include "base_definitions.h"
#include "tag_links.h"
#include "material_effect_events.h"

/* The slots of sound_variants and effect_variants in a global material. A variant is an extra sound or effect that
   the material supplies when something hits it. Slots 0 to 2 match the impact sound size. Projectile hits and
   melee strikes with a melee weapon use slot 0. */
enum e_material_variant_slot
{
	_material_sound_variant_continuous = 3,  /* for sliding and rolling */
	_material_effect_variant_rolling = 3,
	_material_effect_variant_sliding = 4,
	_material_sound_variant_melee = 5,  /* for a melee hit without a melee weapon */
	k_material_variant_count = 7
};

// What a surface is made of. Each global material has its own variants and can refer to a table of responses to
// other materials.
// A physics model names the material by its key. The damage table looks up both armor groups.
struct s_global_material
{
	long key;
	byte unknown04[4];
	short parent_index;
	byte unknown0a[6];
	long armor_group;
	long armor_group_b;  /* a second group, whose factor multiplies the first */
	byte unknown18[4];
	real friction;
	real restitution;
	byte unknown24[0x34 - 0x24];
	long breakable_surface_tag_index;  /* NONE for a material without a breakable surface. */
	s_tag_reference sound_variants[k_material_variant_count];
	s_tag_reference effect_variants[k_material_variant_count];
	byte unknowna8[4];
	s_tag_reference effects_tag;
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
CHECK_OFFSET(s_global_material, effects_tag, 0xac);

class c_surface_material_index;
union point3f;
union vector3f;
struct s_location;

/* Find a global material, by its key or by its index in the table of the globals tag. The first matching key wins.
   A missing key or an index outside the table gives NULL. */
s_global_material *__fastcall global_material_get_by_key(long key);

s_global_material *__fastcall global_material_get_by_index(c_surface_material_index index);

/* Chooses up to three sounds and three effects for an event between two materials. The primary and secondary ones come
   from a table of responses, the material ones from the variants of the material that was hit.
   Sounds and effects are chosen independently. The search starts with the supplied tag unless it is NONE.
   For each entry still missing, the search tries the source material and then its parents.
   Each lookup tries the hit material and its parents. A sound or effect entry can request an extra
   tag from the hit material itself. variant selects a slot from 0 through 6 (e_material_variant_slot).
   NONE skips extra tags.
   Sliding and rolling use fixed slots when extra tags are enabled. Each output is optional.
   Missing tags give NONE, as do events beyond every local camera's range unless ignore_distance is set. */
void __fastcall material_effects_select_tags(
	long tag_index, bool ignore_distance, point3f const *point,
	c_surface_material_index source_material_index, c_surface_material_index hit_material_index,
	long event_index, long variant, long *primary_sound_tag_index, long *primary_effect_tag_index,
	long *material_sound_tag_index, long *material_effect_tag_index,
	long *secondary_sound_tag_index, long *secondary_effect_tag_index);

/* Plays the sounds and effects of an impact. Uses only the supplied response tag, with the distance check enabled.
   Effects and positioned sounds start 0.01 world units off the surface along its normal. Sounds of a local player's
   unit or of something attached to it can play without a position in the world. impact_direction holds the address of
   a vector3f. object_index and sound_scale apply only to the sounds. */
void __fastcall material_effects_play(
	long tag_index, long object_index, long event_index, long variant,
	c_surface_material_index hit_material_index, point3f const *point, vector3f const *surface_normal,
	long impact_direction, s_location const *location, real sound_scale);

/* Writes the object's global damage material index to material_index and returns that pointer.
   For a biped, first try the material for its living or dead body. If that material is NONE,
   or the object is not a biped, use the default material from the model's first damage record.
   If there is no such record, write g_surface_material_none. */
short *__fastcall object_resolve_damage_material(long object_index, short *material_index);

#endif
