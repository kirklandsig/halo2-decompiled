/* Chooses variations of a sound within a pitch range. */

#ifndef SOUND_PERMUTATION_SELECTION_H
#define SOUND_PERMUTATION_SELECTION_H

#include "base_definitions.h"

struct s_set_ref;
struct s_permutation_group;
struct s_animation_state;
struct s_animation_ref;
struct s_object_ref;
struct s_packed_value;

/* Each random pick of an unused permutation marks it used, even if chance rejects it. */
short __fastcall sound_choose_unused_permutation(
	s_set_ref *ref, short offset, dword *used_mask, short previous, dword *seed, bool *all_used,
	bool mirror);

/* The index of the chunk after the given one, or NONE if there is none or no permutation is given. */
long __fastcall sound_permutation_next_chunk(s_permutation_group *group, short index);

/* The last choice, or NONE when the sound class keeps a separate history. */
short __fastcall sound_get_previous_permutation(s_animation_state *state, s_animation_ref *ref);

/* The permutation to play next, or NONE if none is set or the sound class keeps a separate history. */
long __fastcall sound_get_pending_permutation(s_animation_state *state, s_animation_ref *ref);

/* The first bit of the pitch range in g_sound_permutation_history, or NONE if it has no history there. */
long __fastcall sound_permutation_history_bit_offset(s_animation_state *state, s_animation_ref *ref);

/* The platform playback settings of a sound, 0x34 bytes in the sound globals, or NULL if it has none. */
byte *__fastcall sound_definition_get_platform_playback(s_object_ref *ref);

/* The mask of used permutations of a pitch range. It is 0 if the sound class keeps a separate history or
   there is only one permutation. */
dword __fastcall sound_permutation_get_used_mask(s_animation_ref *ref, s_packed_value *value);

/* Stores the mask that sound_permutation_get_used_mask reads, in the same cases. */
void __fastcall sound_permutation_set_used_mask(s_packed_value *value, s_animation_ref *ref, dword data);

#endif
