/* Stored duration, audible distance and gain limits of a sound. */

#ifndef SOUND_DEFINITION_BOUNDS_H
#define SOUND_DEFINITION_BOUNDS_H

#include "base_definitions.h"

struct s_sound_definition;

/* Used as milliseconds in cooperative play. */
real __fastcall sound_permutation_get_duration(
	long definition_index, long pitch_range_index, long permutation_index);

/* The definition can select the class distance limit in place of its playback maximum. */
real __fastcall sound_definition_get_audible_radius(long definition_index);

long __fastcall sound_definition_gain_lower(s_sound_definition const *definition);
long __fastcall sound_definition_gain_upper(s_sound_definition const *definition);

#endif
