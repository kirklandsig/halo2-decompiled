// @flags /O2 /arch:SSE /Gr
/* Chooses which permutation (variation) of a pitch range a sound plays next. */

#include "base_definitions.h"
#include "globals.h"
#include "sound_permutation_timing.h"
#include "sound_permutation_playback.h"
#include "sound_permutation_selection.h"

/* The pitch range itself remembers the last choice and any choice waiting for its samples. */
struct s_sound_pitch_range_history
{
	byte unknown00[4];
	char previous_permutation;
	char pending_permutation;
	word history_bit_offset;

	void sound_set_previous_permutation(s_sound_history_tag_view *definition, byte permutation_index);
	void sound_set_pending_permutation(s_sound_history_tag_view *definition, short permutation_index);
};

/* For classes with separate history this path starts with an empty mask and does not save the choice. */
// @retail 0x219070
short sound_pitch_range_next_permutation(short pitch_range_index, s_sound_definition const *definition)
{
	s_permutation_set *set =
		&g_sound_globals_definition->sets[definition->pitch_range_base + (short)pitch_range_index];
	s_sound_history_tag_view *history_tag = (s_sound_history_tag_view *)definition;

	// A late load already has a choice. Consume it before drawing another.
	if ((short)sound_get_pending_permutation((s_sound_pitch_range_history *)set, history_tag) != NONE)
	{
		short permutation = (short)sound_get_pending_permutation((s_sound_pitch_range_history *)set, history_tag);
		((s_sound_pitch_range_history *)set)->sound_set_pending_permutation(history_tag, NONE);
		((s_sound_pitch_range_history *)set)->sound_set_previous_permutation(history_tag, (byte)permutation);
		return permutation;
	}

	dword used_mask = sound_permutation_get_used_mask(history_tag, (s_packed_value *)set);
	short permutation = sound_choose_unused_permutation((s_set_ref *)definition, (short)pitch_range_index, &used_mask,
		(short)sound_get_previous_permutation((s_sound_pitch_range_history *)set, history_tag), &g_random_seeds->seed, NULL, false);
	sound_permutation_set_used_mask((s_packed_value *)set, history_tag, used_mask);
	((s_sound_pitch_range_history *)set)->sound_set_previous_permutation(history_tag, (byte)permutation);
	return permutation;
}
