/* SOUND_RECORDS.H: what the sound effects in g_sound_effects (sound_effect_playback.cpp)
   use: the looping sound controllers in g_looping_sound_controllers (looping_sounds.cpp)
   and the state a sound is started from (s_sound_play_state, with the effect
   marker, in sound_playback.h) */
#ifndef SOUND_RECORDS_H
#define SOUND_RECORDS_H

#include "base_definitions.h"
#include "sound_sources.h"
#include "sound_playback.h"

/* looping_sounds.cpp */
long looping_sound_controller_index_of_owner(long definition_index);
long looping_sound_controller_find_and_reference(long definition_index);
long looping_sound_controller_find_or_new(long definition_index);
void looping_sound_controller_release(long index);

long sound_play_with_effect(s_sound_play_state *state, long tag_index);

#endif
