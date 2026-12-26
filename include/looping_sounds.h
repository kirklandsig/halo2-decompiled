/* Looping sounds combine repeating tracks with occasional detail sounds. A controller lets tracks start
   together and follow the same moving source. */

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
	_looping_sound_request_detached_flag = 0x10	/* a repeated start continues the existing loop */
};

/* The flags of a looping sound's definition. */
enum e_looping_sound_definition_flag
{
	_looping_sound_hard_to_see_flag = 0x1,	/* poor visibility in clusters with this background sound */
	_looping_sound_plays_once_flag = 0x2,	/* one permutation, and then the end */
	_looping_sound_fades_others_flag = 0x4,	/* starting by tag calls looping_sound_fade_detached_sources */
	_looping_sound_stays_positioned_flag = 0x8,	/* also on the local player's own unit */
	_looping_sound_object_controller_flag = 0x10,	/* the loops of an object share a controller */
	_looping_sound_synchronized_flag = 0x20,	/* its tracks start together */
	_looping_sound_not_positional_flag = 0x40,
	_looping_sound_shared_flag = 0x80,	/* all sources in the world play a single loop */
	k_looping_sound_needs_controller_flags =
		_looping_sound_object_controller_flag | _looping_sound_synchronized_flag
};

/* Object owners use their index directly. These marks distinguish the other kinds of owner. */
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

/* Takes a reference to the existing controller for this owner. Returns its index, or NONE for no owner, no
   match or unavailable sound. */
long __fastcall looping_sound_controller_find_and_reference(long owner_handle);

/* Drops a reference and frees the controller at zero. NONE leaves the shared fallback alone. */
void __fastcall looping_sound_controller_release(long index);

/* Advances each pooled controller's random sequence by one step. */
void __fastcall looping_sound_controllers_update(void);

/* Returns true if the shared pool of up to 128 playing loops was allocated. */
bool __fastcall looping_sounds_initialize(void);

/* Allocates the controller pool and a separate fallback in game state. Returns true when both are available. */
bool __fastcall looping_sound_controllers_initialize(void);

/* Updates the Doppler shift for loops with this owner. Does nothing without sound or a matching controller. */
void __fastcall looping_sound_controller_update_source(
	long owner_handle, s_sound_source_location const *source);

/* Starts ready groups together. resuming_playback selects groups that were playing before a pause. Otherwise
   only newly ready groups start. */
void __fastcall looping_sound_controllers_synchronize(bool resuming_playback);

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

/* Feeds a track's voice one chunk at a time and updates its pitch, gain and effects.
   gain is in decibels and includes the listener mix and master volume. */
void __fastcall looping_sound_feed_voice(
	short voice_index, real gain, s_looping_channel_spatialization const *spatialization);

/* Starts, continues or ends the loop for this definition and source identifier. controller_owner_key groups
   tracks for synchronization. state is an e_looping_sound_request, flags are e_looping_sound_request_flag
   bits and sound_flags are e_sound_flag bits. A nonzero fade_duration in seconds replaces the normal ending.
   True tells the source it can stop updating the loop. A definition index of NONE always returns true. */
bool __fastcall looping_sound_start_or_continue(
	long definition_index, dword sound_flags, long identifier, long controller_owner_key,
	s_sound_source_location *source, long state, dword flags, real fade_duration);

#endif
