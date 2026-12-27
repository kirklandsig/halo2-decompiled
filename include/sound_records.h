/* A sound can start companion sounds. Loops with the same owner share a controller.
   A loop that requests synchronization uses the controller to start its tracks together.
   The owner is an object index or a looping sound or effect index marked with the
   corresponding e_sound_owner_mark. */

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

/* Start the sound even if no companion effect is available. Attaching an effect changes the
   source and marker in state and can supply a controller. Return the sound index, or NONE
   on failure after freeing any effect just allocated. */
long sound_play_with_effect(s_sound_play_state *state, long tag_index);

#endif
