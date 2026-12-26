/* A looping sound plays tracks and occasional detail sounds. */

#ifndef LOOPING_SOUNDS_H
#define LOOPING_SOUNDS_H

#include "base_definitions.h"

/* What the source of a loop asks for. */
enum e_looping_sound_request
{
	_looping_sound_request_begin,
	_looping_sound_request_go_on,
	_looping_sound_request_end
};

enum e_looping_sound_request_flag
{
	_looping_sound_request_alternate_flag = 0x1,	/* the alternate version of the tracks */
	_looping_sound_request_finishes_alone_flag = 0x2,	/* its sounds may end without further requests */
	_looping_sound_request_no_details_flag = 0x4,
	_looping_sound_request_detached_flag = 0x10	/* a start does not play the intro again */
};

/* The flags of a looping sound's definition. */
enum e_looping_sound_definition_flag
{
	_looping_sound_hard_to_see_flag = 0x1,	/* poor visibility in clusters with this background sound */
	_looping_sound_plays_once_flag = 0x2,	/* one permutation, and then the end */
	_looping_sound_fades_others_flag = 0x4,	/* detached loops fade out when it starts */
	_looping_sound_stays_positioned_flag = 0x8,	/* also on the local player's own unit */
	_looping_sound_object_controller_flag = 0x10,	/* the loops of an object share a controller */
	_looping_sound_synchronized_flag = 0x20,	/* its tracks start together */
	_looping_sound_not_positional_flag = 0x40,
	_looping_sound_shared_flag = 0x80,	/* all sources in the world play a single loop */
	k_looping_sound_needs_controller_flags = _looping_sound_object_controller_flag | _looping_sound_synchronized_flag
};

/* What a loop or a controller belongs to is given by an index: that of an object, or one that is marked. */
enum e_sound_owner_mark
{
	_sound_owner_looping_sound_mark = 0x2000,
	_sound_owner_effect_mark = 0x4000,
	_sound_owner_shared_tag_mark = 0x6000,
	_sound_owner_ambient_tag_mark = 0x8000
};

class c_synchronized_sound_group;
struct s_sound_source_location;
struct s_looping_track_sound;
struct s_looping_channel_spatialization;
struct s_looping_channel_properties;

/* Sounds without a controller index use the shared fallback. */
c_synchronized_sound_group *__fastcall looping_sound_controller_from_index(long index);

long __fastcall looping_sound_controller_find_and_reference(long owner_handle);
void __fastcall looping_sound_controller_release(long index);

/* Advance the shared random sequence once per sound update for each controller in the pool. */
void __fastcall looping_sound_controllers_update(void);

/* The playback pool holds up to 128 active loops across all sources. */
bool __fastcall looping_sounds_initialize(void);

/* Reserve a separate fallback in game state so loops can still play without a pooled controller. Include
   its alignment padding in the size added to the game state checksum. */
bool __fastcall looping_sound_controllers_initialize(void);

void __fastcall looping_sound_controller_update_source(
	long owner_handle, s_sound_source_location const *source);

/* Resuming playback synchronizes groups that were playing before the pause. At the end of a frame, a new
   group can start as soon as all its sounds are ready. */
void __fastcall looping_sound_controllers_synchronize(bool initial_playback);

/* When the loaded structure changes, look up the new leaf and cluster for each spatial loop. */
void __fastcall looping_sound_update_locations(void);

/* Gain and detail sounds follow the sound clock. Only a source update drops stale loops and selects new
   pitch ranges. */
void __fastcall looping_sounds_update(bool sources_updated);

/* The sound class sets the speaker routing. A shared loop supplies its own four speaker gains. The effect
   takes the sound's age in whole seconds along with its scale and direction. */
void __fastcall sound_voice_build_channel_properties(
	short voice_index, s_looping_track_sound *sound, s_looping_channel_spatialization const *spatialization,
	s_looping_channel_properties *properties);

/* Feed a track's voice one chunk at a time and update its pitch, gain and effects. */
void __fastcall looping_sound_feed_voice(
	short voice_index, real gain, s_looping_channel_spatialization const *spatialization);

/* state is an e_looping_sound_request and flags are e_looping_sound_request_flag. A stop can take several
   updates while the tracks play their endings or fade out. A true result tells the source it can stop
   updating this loop. */
bool __fastcall looping_sound_start_or_continue(
	long definition_index, dword sound_flags, long identifier, long controller_owner_key,
	s_sound_source_location *source, long state, dword flags, real fade_duration);

#endif
