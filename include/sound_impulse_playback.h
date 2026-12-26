/* Plays a sound once for a script or a line of dialogue, on an object or without a place, and keeps track
   of it in one of the 16 slots for such sounds. */

#ifndef SOUND_IMPULSE_PLAYBACK_H
#define SOUND_IMPULSE_PLAYBACK_H

#include "base_definitions.h"

/* Use the object's head marker, or play without a position for object_index NONE. A placement
   angle on the sound tag puts it relative to the listener even without an object.
   label selects platform playback settings or is NONE. Clamp scale to 0 through 1 and ignore
   both gains. duration_address is zero or points to a real that receives seconds or zero on failure. */
void __stdcall sound_impulse_slot_play_permutation(
	long tag_index, long object_index, real scale,
	long first_decibels, long second_decibels,
	long label, long duration_address);

#endif
