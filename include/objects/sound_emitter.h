/* A sound emitter is a sound scenery object. It plays loops at a place chosen by the scenario. Placement can
   change the sound's height, range and cone of audibility. */

#ifndef SOUND_EMITTER_H
#define SOUND_EMITTER_H

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "layout_checks.h"

/* The entries of sound_overrides, one dword for each setting. The distance mode is the first byte of its dword.
   The others are the bits of reals. Placement copies whole dwords, including the padding after the distance mode. */
enum e_sound_override_word
{
	_sound_override_distance_mode,
	_sound_override_height,
	_sound_override_minimum_distance,
	_sound_override_maximum_distance,
	_sound_override_inner_cone_angle,
	_sound_override_outer_cone_angle,
	_sound_override_outer_cone_gain,
	k_sound_override_count
};

/* A sound scenery object, with the settings from its placement. Its loops use them unless the game starts and stops
   the loop directly (explicit control). The distance mode is an e_sound_distance_mode.
   A column extends upward from the object by its height. Height and distances are in world units.
   Positive distances and cone angles in radians override the defaults, as does a negative outer gain in dB. */
struct s_sound_emitter_datum
{
	long definition_index;
	dword object_flags; /* sound_emitter_create turns off shadows */
	byte unknown008[0x12c - 8];
	dword sound_overrides[k_sound_override_count];
};
CHECK_SIZE(s_sound_emitter_datum, 0x148);

/* The object header in g_object_headers points to the scenery datum. */
struct s_sound_emitter_object_header
{
	byte unknown00[8];
	s_sound_emitter_datum *datum;
};
CHECK_SIZE(s_sound_emitter_object_header, 12);

/* The scenario stores the seven override words at the end of each placement. */
struct s_sound_emitter_placement
{
	byte unknown00[0x34];
	dword sound_overrides[k_sound_override_count];
};
CHECK_SIZE(s_sound_emitter_placement, 0x50);

struct s_sound_emitter_type_definition;

extern s_sound_emitter_type_definition g_object_type_sound_scenery;

/* Returns the sound scenery record for object_index. The caller must supply a live sound scenery object. */
inline s_sound_emitter_datum *sound_emitter_get(long object_index)
{
	return ((s_sound_emitter_object_header *)g_object_headers->data)[object_index & k_record_pool_index_mask].datum;
}

#endif
