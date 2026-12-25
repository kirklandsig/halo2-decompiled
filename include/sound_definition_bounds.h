/* Facts about a sound's definition: how many samples a permutation has, how far away the sound can be
   heard, and between which gains it plays. */

#ifndef SOUND_DEFINITION_BOUNDS_H
#define SOUND_DEFINITION_BOUNDS_H

#include "base_definitions.h"

struct s_sound_definition;

real __fastcall sound_permutation_sample_count(
	long definition_index, long pitch_range_index, long permutation_index);

/* Flag 0x800 selects the class distance limit in place of the playback maximum. */
real __fastcall sound_definition_get_audible_radius(long definition_index);

long __fastcall sound_definition_gain_lower(s_sound_definition const *definition);
long __fastcall sound_definition_gain_upper(s_sound_definition const *definition);

#endif
