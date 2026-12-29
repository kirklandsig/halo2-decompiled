/* Chooses a variation of a sound and records which variations have been tried.
   Each variation is a permutation. A pitch range groups the permutations for one band of pitch.
   A class can keep its history in g_sound_permutation_history. Otherwise the pitch range and
   the map's used bits record the choices.
   Two other lookups find the next chunk of sample data and the sound's default platform playback
   settings, the filters, oscillators and effects that the sound device applies. */

#ifndef SOUND_PERMUTATION_SELECTION_H
#define SOUND_PERMUTATION_SELECTION_H

#include "base_definitions.h"

struct s_sound_definition;
struct s_sound_pitch_range;
struct s_sound_permutation;
struct s_sound_platform_playback_settings;

/* Choose a random permutation that used_mask does not mark and return its index within the pitch range.
   The range must be nonempty. Each draw advances the seed. Repeats cost only a draw.
   A new choice counts toward used_mask even if its skip chance rejects it. Mirroring replaces skip
   chances of at least half with one minus the chance. The last draw wins after twice as many
   rejections as choices.

   The function clears a full mask itself before it tests a draw. The first reset keeps previous marked if another choice
   exists and previous isn't NONE. Optional all_used reports whether any draw filled the mask.
   At 32 choices the console treats the mask as full on every draw. */
short __fastcall sound_choose_unused_permutation(
	s_sound_definition *definition, short pitch_range_index, dword *used_mask, short previous, dword *seed,
	bool *all_used, bool mirror_skip_chance);

/* Returns the index of the next chunk of sample data within the permutation.
   Returns NONE at the end or for a NULL permutation. */
long __fastcall sound_permutation_next_chunk(s_sound_permutation *permutation, short chunk_index);

/* Return the last choice within this range, or NONE if there is no previous choice or the class
   keeps a separate history. */
short __fastcall sound_get_previous_permutation(s_sound_pitch_range *pitch_range, s_sound_definition *definition);

/* A choice saved for the next play, or NONE if absent or the class has separate history. */
long __fastcall sound_get_pending_permutation(s_sound_pitch_range *pitch_range, s_sound_definition *definition);

/* Returns the bit offset where this pitch range starts in g_sound_permutation_history.
   Returns NONE if the range has no entry there. */
long __fastcall sound_permutation_history_bit_offset(s_sound_pitch_range *pitch_range, s_sound_definition *definition);

/* Returns the sound tag's default platform playback settings, or NULL if it has none. */
s_sound_platform_playback_settings *__fastcall sound_definition_get_platform_playback(s_sound_definition *definition);

/* Read the range's used bits from the sound globals. Ranges with at most one choice and classes
   with separate history return zero. Both mask functions copy whole bytes starting at the byte
   containing history_bit_offset. The stored mask must fit in a dword. */
dword __fastcall sound_permutation_get_used_mask(s_sound_definition *definition, s_sound_pitch_range *range);

/* Save the used bits in the sound globals unless the class has separate history or the range
   has at most one choice. */
void __fastcall sound_permutation_set_used_mask(s_sound_pitch_range *range, s_sound_definition *definition,
	dword used_mask);

#endif
