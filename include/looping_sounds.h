/* A looping sound plays tracks and occasional detail sounds. */

#ifndef LOOPING_SOUNDS_H
#define LOOPING_SOUNDS_H

#include "base_definitions.h"

class c_synchronized_sound_group;
struct s_sound_source_location;
struct s_looping_track_sound;
struct s_looping_channel_spatialization;
struct s_looping_channel_properties;

/* Sounds without a controller index use the shared fallback. */
c_synchronized_sound_group *__fastcall looping_sound_controller_from_index(long index);

long __fastcall looping_sound_controller_find_and_reference(long definition_index);
void __fastcall looping_sound_controller_release(long index);

/* Advance the shared random sequence once per sound update for each controller in the pool. */
void __fastcall looping_sound_controllers_update(void);

/* The playback pool holds up to 128 active loops across all sources. */
bool __fastcall looping_sounds_initialize(void);

/* Reserve a separate fallback in game state so loops can still play without a pooled controller. Include
   its alignment padding in the size added to the game state checksum. */
bool __fastcall looping_sound_controllers_initialize(void);

void __fastcall looping_sound_controller_update_source(
	long definition_index, s_sound_source_location const *source);

/* Resuming playback synchronizes groups that were playing before the pause. At the end of a frame, a new
   group can start as soon as all its sounds are ready. */
void __fastcall looping_sound_controllers_synchronize(bool initial_playback);

/* When the loaded structure changes, look up the new leaf and cluster for each spatial loop. */
void __fastcall looping_sound_update_locations(void);

/* Gain and detail sounds follow the sound clock. Only a source update drops stale loops and selects new
   pitch ranges. */
void __fastcall looping_sounds_update(bool update);

/* The sound class sets the speaker routing. A shared loop supplies its own four speaker gains. The effect
   takes the sound's age in whole seconds along with its scale and direction. */
void __fastcall sound_voice_build_channel_properties(
	short voice_index, s_looping_track_sound *sound, s_looping_channel_spatialization const *spatialization,
	s_looping_channel_properties *properties);

/* Feed a track's voice one chunk at a time and update its pitch, gain and effects. */
void __fastcall looping_sound_feed_voice(
	short voice_index, real gain, s_looping_channel_spatialization const *spatialization);

/* State 0 starts a loop, 1 continues it and 2 requests a stop. A stop can take several updates while the
   tracks play their endings or fade out. A true result tells the source it can stop updating this loop. */
bool __fastcall looping_sound_start_or_continue(
	long definition_index, dword sound_flags, long identifier, long controller_definition_index,
	s_sound_source_location *source, long state, dword flags, real fade_duration);

#endif
