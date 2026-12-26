/* Plays a sound once for a script or a line of dialogue, on an object or without a place, and keeps track
   of it in one of the 16 slots for such sounds. */

#ifndef SOUND_IMPULSE_PLAYBACK_H
#define SOUND_IMPULSE_PLAYBACK_H

#include "base_definitions.h"

/* Playback clamps scale to the range 0 to 1 and ignores the two gain arguments. A nonzero
   duration_address receives the duration in seconds or zero if playback fails. */
void __stdcall sound_impulse_slot_play_permutation(
	long tag_index, long object_index, real scale,
	long first_decibels, long second_decibels,
	long label, long duration_address);

#endif
