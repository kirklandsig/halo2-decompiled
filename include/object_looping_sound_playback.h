/* Starting, updating and stopping the looping sounds of objects, effects, impacts and scripts, and the 16
   slots for sounds that play once, with the time each has left. */

#ifndef OBJECT_LOOPING_SOUND_PLAYBACK_H
#define OBJECT_LOOPING_SOUND_PLAYBACK_H

#include "base_definitions.h"

/* Reuses the slot for this tag, fading its source only if active is false. */
long __fastcall sound_impulse_slot_acquire(long tag_index);

/* Returns the time left of the permutation a slot plays for this sound, in thirtieths of a second. */
long __fastcall sound_impulse_permutation_time_left(long tag_index);

/* Returns the game ticks left of an interval that began when the sound was started, or 0 when it is over.
   The interval is given in thirtieths of a second, despite the parameter's name. */
long __fastcall sound_impulse_get_remaining_ticks(long datum_index, long seconds);

/* Fades out the sound with this tag that a slot plays, and frees the slot. */
void __fastcall sound_impulse_slot_fade_and_release(long datum_index);

/* Requests a stop for an explicitly controlled loop and returns a pointer to its flags. */
word *__fastcall object_looping_sound_request_stop(long datum_index);

/* Selects normal or alternate playback for the tracks of a looping sound. */
void __fastcall object_looping_sound_set_alternate(long datum_index, bool set);

/* Tells whether the first path is longer than the second, for sorting sound paths by distance. */
long __stdcall sound_path_is_farther(long a, long b, real const *values);

/* Creates a silent looping sound that follows an object at one of its attachments, or an ambient one when
   no object is given. The value is the name of the object's function that controls it. */
long __fastcall looping_sound_new_attached(long tag_index, long object_index, short marker_index, long value);

/* Creates a looping sound that plays at a given scale until it is told to stop, on an object or on none. */
long __fastcall looping_sound_create(long tag_index, long object_index, real value);

/* Creates a looping sound that follows an impact; value is the index of the impact. */
long __fastcall looping_sound_attach_to_impact(long tag_index, long value);

/* Creates a looping sound that follows an effect; value is the index of the effect. */
long __fastcall looping_sound_attach_to_effect(long tag_index, long value);

/* Requests the normal ending of the active looping sound with this tag. */
void __fastcall looping_sound_stop_by_tag(long tag_index);

/* Requests a ten millisecond fade for the active looping sound with this tag. */
void __fastcall looping_sound_stop_tag_quickly(long tag_index);

/* Returns the time left of a sound in thirtieths of a second, by the duration in milliseconds that its tag
   holds. */
long __fastcall sound_impulse_tag_time_left(long datum_index);

/* Works out whether a loop should play now, passes its place and state on to the sound system, and keeps
   its playback state. A loop under explicit control that was told to stop is released once it is
   silent. */
void __stdcall object_looping_sound_update(long datum_index);

#endif
