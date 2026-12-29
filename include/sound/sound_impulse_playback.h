/* Plays a sound once for a script or a line of dialogue, on an object or without a place, and keeps track
   of it in one of the 16 slots for such sounds. */

#ifndef SOUND_IMPULSE_PLAYBACK_H
#define SOUND_IMPULSE_PLAYBACK_H

#include "base_definitions.h"

/* Plays a sound once and keeps track of it in one of the slots. The slot picks a permutation (variation) of the
   sound, or leaves the choice to playback if the sound has several pitch ranges. If the tag has a slot already,
   its old sound fades out, unless the slot holds a unit to animate. The sound comes from the object's head
   marker, or its first node if it has none. It has no position for object_index NONE, but a placement angle on
   the sound tag puts it relative to the listener even then. label selects platform playback settings (the filters,
   oscillators and effects that the sound device applies to the sound) or is NONE. scale is clamped to 0 through 1
   and both gains are ignored. duration_address is zero or points to a real that receives seconds, or zero on
   failure. */
void __stdcall sound_impulse_slot_play_permutation(
	long tag_index, long object_index, real scale,
	long first_decibels, long second_decibels,
	long label, long duration_address);

#endif
