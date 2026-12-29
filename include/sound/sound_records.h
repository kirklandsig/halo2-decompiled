/* Declares the functions that find or create the controller of a group of loops, and the one that starts a sound
   together with its effect.
   Loops with the same owner share a controller (c_looping_sound_control in looping_sounds.h).
   A loop that requests synchronization uses the controller to start its tracks together.
   The owner is an object index or a looping sound or effect index marked with the
   corresponding e_sound_owner_mark.
   An effect (s_sound_effect in sound_effect_playback.h) plays companion sounds and loops alongside a sound. */

#ifndef SOUND_RECORDS_H
#define SOUND_RECORDS_H

#include "base_definitions.h"
#include "sound_sources.h"
#include "sound_playback.h"

/* Find the owner's controller. Return NONE for no match, owner NONE or unavailable sound. */
long looping_sound_controller_index_of_owner(long owner_handle);

/* Take a reference to the owner's controller and return its index. Create the controller if needed.
   Return NONE for owner NONE, unavailable sound or a full pool when a new controller is needed. */
long looping_sound_controller_find_or_new(long owner_handle);

/* Start the sound of a tag as state asks, with the companion effect named by its platform playback
   settings if available. Attaching an effect changes the source and marker in state and can supply
   a controller or force audibility. Return the sound index, or NONE on failure. Failure frees the
   new effect but leaves its changes to state in place. */
long sound_play_with_effect(s_sound_play_state *state, long tag_index);

#endif
