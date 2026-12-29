// @flags /O2 /arch:SSE /Gr
/* Chooses which permutation (variation) of a pitch range a sound plays next. */

#include "base_definitions.h"
#include "globals.h"
#include "sound_permutation_timing.h"
#include "sound_permutation_playback.h"
#include "sound_permutation_selection.h"

/* Returns the index of the next permutation within the pitch range.
   Uses and clears any choice that sound_playbacks_assign_voices saves when data is late.
   Otherwise chooses an unused permutation. For classes with separate history this path starts with an empty
   mask and does not save the choice. */
// @retail 0x219070
short sound_pitch_range_next_permutation(short pitch_range_index, s_sound_definition const *definition)
{
	s_sound_pitch_range *set =
		&g_sound_globals_definition->pitch_ranges[definition->pitch_range_base + (short)pitch_range_index];
	s_sound_definition *history_tag = (s_sound_definition *)definition;

	// sound_playbacks_assign_voices saved this choice when it stopped a sound whose first chunk
	// was missing. Play it next without drawing again or changing the used mask.
	if ((short)sound_get_pending_permutation(set, history_tag) != NONE)
	{
		short permutation = (short)sound_get_pending_permutation(set, history_tag);
		set->sound_set_pending_permutation(history_tag, NONE);
		set->sound_set_previous_permutation(history_tag, (byte)permutation);
		return permutation;
	}

	dword used_mask = sound_permutation_get_used_mask(history_tag, set);
	short permutation = sound_choose_unused_permutation(history_tag, (short)pitch_range_index, &used_mask,
		(short)sound_get_previous_permutation(set, history_tag), &g_random_seeds->local_seed, NULL, false);
	sound_permutation_set_used_mask(set, history_tag, used_mask);
	set->sound_set_previous_permutation(history_tag, (byte)permutation);
	return permutation;
}
