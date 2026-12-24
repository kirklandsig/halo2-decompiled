/* What sound effects use from the other sound files: the controllers of looping sounds, kept in
   g_looping_sound_controllers, and the call that plays a sound through its effect. */
#ifndef SOUND_RECORDS_H
#define SOUND_RECORDS_H

#include "base_definitions.h"
#include "sound_sources.h"
#include "sound_playback.h"

/* defined in looping_sounds.cpp */
long looping_sound_controller_index_of_owner(long definition_index);
long looping_sound_controller_find_and_reference(long definition_index);
long looping_sound_controller_find_or_new(long definition_index);
void looping_sound_controller_release(long index);

/* defined in sound_effect_playback.cpp */
long sound_play_with_effect(s_sound_play_state *state, long tag_index);

#endif
