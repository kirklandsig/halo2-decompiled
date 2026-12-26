/* Chooses variations of a sound within a pitch range. */

#ifndef SOUND_PERMUTATION_SELECTION_H
#define SOUND_PERMUTATION_SELECTION_H

#include "base_definitions.h"

struct s_set_ref;
struct s_permutation_group;
struct s_sound_pitch_range_history;
struct s_sound_history_tag_view;
struct s_sound_platform_tag_view;
struct s_packed_value;

/* Each random pick of an unused permutation marks it used, even if chance rejects it. */
short __fastcall sound_choose_unused_permutation(
	s_set_ref *definition, short pitch_range_index, dword *used_mask, short previous, dword *seed,
	bool *all_used, bool mirror_skip_chance);

/* The index of the chunk after the given one, or NONE if there is none or no permutation is given. */
long __fastcall sound_permutation_next_chunk(s_permutation_group *permutation, short chunk_index);

/* The last choice, or NONE when the sound class keeps a separate history. */
short __fastcall sound_get_previous_permutation(s_sound_pitch_range_history *state, s_sound_history_tag_view *definition);

/* The permutation to play next, or NONE if none is set or the sound class keeps a separate history. */
long __fastcall sound_get_pending_permutation(s_sound_pitch_range_history *state, s_sound_history_tag_view *definition);

/* The first bit of the pitch range in g_sound_permutation_history, or NONE if it has no history there. */
long __fastcall sound_permutation_history_bit_offset(s_sound_pitch_range_history *state, s_sound_history_tag_view *definition);

/* The platform playback settings of a sound, or NULL if it has none. */
byte *__fastcall sound_definition_get_platform_playback(s_sound_platform_tag_view *definition);

/* The mask of used permutations of a pitch range. It is 0 if the sound class keeps a separate history or
   there is only one permutation. */
dword __fastcall sound_permutation_get_used_mask(s_sound_history_tag_view *definition, s_packed_value *range);

/* Stores the mask that sound_permutation_get_used_mask reads, in the same cases. */
void __fastcall sound_permutation_set_used_mask(s_packed_value *range, s_sound_history_tag_view *definition,
	dword used_mask);

#endif
