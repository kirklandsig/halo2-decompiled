/* Starts, updates and stops looping sounds for objects, effects, impacts and scripts.
   Tracks the time left in 16 slots for sounds that play once. Also compares paths to
   background sounds and sound environments by distance. */

#ifndef OBJECT_LOOPING_SOUND_PLAYBACK_H
#define OBJECT_LOOPING_SOUND_PLAYBACK_H

#include "base_definitions.h"

/* What a looping sound of g_object_looping_sounds follows. */
enum e_object_looping_sound_type
{
	_object_looping_sound_ambient,	/* the surroundings of the listener */
	_object_looping_sound_on_object,
	_object_looping_sound_on_impact,
	_object_looping_sound_on_effect,
	_object_looping_sound_detached	/* nothing; it can have a time at which it ends */
};

/* Playback state maintained by object_looping_sound_update. */
enum e_object_looping_sound_state
{
	_object_looping_sound_started,
	_object_looping_sound_playing,
	_object_looping_sound_ending,
	_object_looping_sound_silent
};

/* Bit numbers in a loop's flags. Bit 6 marks a detached loop started during a cutscene.
   The combined mask tests for a stop request or either fade mode. */
enum e_object_looping_sound_bit
{
	_object_looping_sound_explicit_control_bit,	/* the game starts and stops this loop directly */
	_object_looping_sound_stop_requested_bit,
	_object_looping_sound_timed_fade_bit,
	_object_looping_sound_fast_fade_bit,
	_object_looping_sound_alternate_bit,	/* the alternate version of its tracks */
	_object_looping_sound_active_for_tag_bit,	/* the one that scripts mean when they name the tag */
	_object_looping_sound_detached_in_cutscene_bit,
	_object_looping_sound_no_details_bit,
	_object_looping_sound_was_audible_bit,
	_object_looping_sound_wanted_bit,	/* requested by the current ambient sound update */
	k_object_looping_sound_stop_flags = (1 << _object_looping_sound_stop_requested_bit) |
		(1 << _object_looping_sound_timed_fade_bit) | (1 << _object_looping_sound_fast_fade_bit)
};

/* Reserves a slot for a sound that plays once and returns its index or NONE. Records the start tick.
   Reuses a matching tag's slot. It fades the old sound unless tracks_unit_animation is set.
   In that case the slot holds the index of the unit whose animation follows the sound.
   With no matching tag, it takes the first free or expired slot, or returns NONE when all are busy.
   If the sound has a single pitch range, it also chooses a permutation (a variation of the sound).
   With several ranges playback chooses later. */
long __fastcall sound_impulse_slot_acquire(long tag_index);

/* Returns the time left in thirtieths of a second, or zero if the slot is missing or the time is over.
   Uses the duration of the slot's permutation, or the whole tag's if the choice was left to playback. */
long __fastcall sound_impulse_permutation_time_left(long tag_index);

/* Returns game ticks left in the supplied interval from the slot's start tick. The duration is in
   thirtieths of a second. A missing slot or expired interval gives zero. */
long __fastcall sound_impulse_get_remaining_ticks(long tag_index, long duration_in_thirtieths);

/* Fades the source and frees its slot. Does nothing if the tag has no slot. */
void __fastcall sound_impulse_slot_fade_and_release(long tag_index);

/* Sets the stop bit and returns the address of the flags. Only explicitly controlled loops use this
   bit to decide whether to keep playing. */
word *__fastcall object_looping_sound_request_stop(long datum_index);

/* Selects normal or alternate playback for the tracks of a looping sound. */
void __fastcall object_looping_sound_set_alternate(long datum_index, bool use_alternate);

/* Returns 1 if the path to the first sound source is longer, 0 otherwise. */
long __stdcall sound_path_is_farther(long first_source_index, long second_source_index, real const *distances);

/* Creates a silent loop on an object, or an ambient loop if object_index is NONE.
   attachment_index selects the object's attachment marker, or NONE for the first node.
   The named object function controls both playback and scale. A zero name stands for the number 1,
   which counts as on.
   An ambient loop has no such function, so the caller must set explicit control and the scale before
   the first update. All four creation calls return a loop index or NONE for a missing tag or a full pool. */
long __fastcall looping_sound_new_attached(
	long tag_index, long object_index, short attachment_index, long function_name);

/* Creates an explicitly controlled loop at the given scale. An object index of NONE makes it ambient. */
long __fastcall looping_sound_create(long tag_index, long object_index, real scale);

/* Creates a loop that follows an impact and takes its position and scale from it. */
long __fastcall looping_sound_attach_to_impact(long tag_index, long impact_index);

/* Creates a loop that follows an effect and takes its position, facing and scale from it. */
long __fastcall looping_sound_attach_to_effect(long tag_index, long effect_index);

/* Requests the normal ending if the tag has an active loop. */
void __fastcall looping_sound_stop_by_tag(long tag_index);

/* Requests a ten millisecond fade if the tag has an active loop. A timed fade takes precedence. */
void __fastcall looping_sound_stop_tag_quickly(long tag_index);

/* Returns the time left in thirtieths of a second, or zero if the slot is missing or expired.
   Uses the full tag duration in milliseconds. Requires a valid tag. */
long __fastcall sound_impulse_tag_time_left(long tag_index);

/* Starts, continues or ends playback according to the object function or an explicit stop request.
   A positional loop outside every listener's range skips playback. A stopped loop that was out of
   range can skip its ending. An explicitly stopped loop is released once silent. */
void __stdcall object_looping_sound_update(long datum_index);

#endif
