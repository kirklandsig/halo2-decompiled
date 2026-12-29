/* Stored duration, audible distance and gain limits of a sound. */

#ifndef SOUND_DEFINITION_BOUNDS_H
#define SOUND_DEFINITION_BOUNDS_H

#include "base_definitions.h"

struct s_sound_definition;

/* Returns the stored duration in milliseconds of a permutation (a variation of a sound), used in
   cooperative play. The pitch range is relative to the sound tag and the permutation is relative to
   that range. */
real __fastcall sound_permutation_get_duration(
	long definition_index, long pitch_range_index, long permutation_index);

/* Returns the maximum distance in world units, from the playback bounds unless the tag selects
   the sound class maximum. */
real __fastcall sound_definition_get_audible_radius(long definition_index);

/* Return the gain endpoints for source scales zero (lower) and one (upper), as the bits of a real
   in decibels. Each adds the class and playback gains. Playback interpolates in linear gain
   without clamping the source scale. */
long __fastcall sound_definition_gain_lower(s_sound_definition const *definition);
long __fastcall sound_definition_gain_upper(s_sound_definition const *definition);

#endif
