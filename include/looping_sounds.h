/* Looping sounds combine repeating tracks with occasional detail sounds. A controller lets tracks start
   together and follow the same moving source. One-shot sounds and looping tracks share the channel
   settings built by sound_voice_build_channel_properties. */

#ifndef LOOPING_SOUNDS_H
#define LOOPING_SOUNDS_H

#include "real_math_types.h"
#include "sound_playback.h"
#include "sound_speaker_gains.h"
#include "layout_checks.h"
#include "base_definitions.h"
#include "tag_links.h"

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
	_looping_sound_plays_once_flag = 0x2,	/* end after the current permutation (variation of a sound) unless the track advances to another phase */
	_looping_sound_fades_others_flag = 0x4,	/* starting by tag calls looping_sound_fade_detached_sources */
	_looping_sound_stays_positioned_flag = 0x8,	/* also on the local player's own unit */
	_looping_sound_object_controller_flag = 0x10,	/* the loops of an object share a controller */
	_looping_sound_synchronized_flag = 0x20,	/* its tracks start together */
	_looping_sound_not_positional_flag = 0x40,
	_looping_sound_shared_flag = 0x80,	/* sources positioned in the world or relative to a listener share one loop */
	k_looping_sound_needs_controller_flags =
		_looping_sound_object_controller_flag | _looping_sound_synchronized_flag
};

enum e_looping_detail_flag
{
	_looping_detail_not_with_alternate_flag = 0x1,
	_looping_detail_only_with_alternate_flag = 0x2,
	_looping_detail_starts_at_once_flag = 0x4	/* without the first random delay */
};

struct s_looping_detail_definition
{
	byte unknown00[8];
	long sound_definition_index;
	real period_lower;
	real period_upper;
	byte unknown14[4];
	dword flags;	/* e_looping_detail_flag */
	real yaw_lower;
	real yaw_upper;
	real pitch_lower;
	real pitch_upper;
	real distance_lower;
	real distance_upper;
};

// A track can play a transition on a separate voice while the loop continues.
enum e_looping_track_flag
{
	_looping_track_overlaps_start_bit = 0,
	_looping_track_overlaps_end_bit = 1,
	_looping_track_crossfades_alternate_bit = 2,
	_looping_track_overlaps_alternate_end_bit = 4,
	_looping_track_overlaps_start_flag = 1 << _looping_track_overlaps_start_bit,
	_looping_track_crossfades_alternate_flag = 1 << _looping_track_crossfades_alternate_bit,
	_looping_track_overlaps_alternate_end_flag = 1 << _looping_track_overlaps_alternate_end_bit
};

struct s_looping_track_definition
{
	long unknown00;
	dword flags;	/* e_looping_track_flag */
	dword base_gain;	/* decibels, stored as the bits of a real */
	real fade_in_duration;
	real fade_out_duration;
	s_tag_reference start_sound;
	s_tag_reference loop_sound;
	s_tag_reference end_sound;
	s_tag_reference alternate_loop_sound;
	s_tag_reference alternate_end_sound;
	short speaker_mode;	/* c_sound_effects::add_source_mixbins */
	short unknown3e;
	s_tag_reference alternate_start_sound;
	s_tag_reference alternate_transition_sound;
	real crossfade_duration;
	real alternate_fade_out_duration;
};
CHECK_OFFSET(s_looping_track_definition, loop_sound.tag_index, 0x20);
CHECK_OFFSET(s_looping_track_definition, speaker_mode, 0x3c);
CHECK_SIZE(s_looping_track_definition, 0x58);

struct s_looping_sound_tag
{
	dword flags;	/* e_looping_sound_definition_flag */
	real duration;	/* seconds for a detached loop */
	byte unknown08[4];
	real minimum_distance;
	real maximum_distance;
	byte unknown14[8];
	long track_count;
	s_looping_track_definition *tracks;
	long detail_sound_count;
	s_looping_detail_definition *detail_sounds;
};
CHECK_OFFSET(s_looping_sound_tag, track_count, 0x1c);
CHECK_OFFSET(s_looping_sound_tag, tracks, 0x20);
CHECK_OFFSET(s_looping_sound_tag, detail_sounds, 0x28);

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

/* How one voice reaches the speakers. The spatialize callback of the sound's source can change the first
   five fields. For a shared loop the callback also supplies the four speaker gains. Gains are decibels
   stored as real bits, except that position_gain is linear. relative_position is in the listener's frame. */
struct s_looping_channel_spatialization
{
	dword output_flags;	/* e_sound_output_flag */
	long voice_gain;
	long nonspatial_gain;
	long left_gain;
	long right_gain;
	real doppler_scale;
	real position_gain;
	vector3f relative_position;
	long speaker_gains[k_sound_corner_speaker_count];
};
CHECK_SIZE(s_looping_channel_spatialization, 0x38);
CHECK_OFFSET(s_looping_channel_spatialization, position_gain, 0x18);
CHECK_OFFSET(s_looping_channel_spatialization, relative_position, 0x1c);
CHECK_OFFSET(s_looping_channel_spatialization, speaker_gains, 0x28);

struct s_looping_channel_properties;

/* Returns the indexed controller or the shared fallback for NONE. */
c_synchronized_sound_group *__fastcall looping_sound_controller_from_index(long index);

/* Takes a reference to the existing controller for this owner. Returns its index, or NONE for no owner, no
   match or unavailable sound. */
long __fastcall looping_sound_controller_find_and_reference(long owner_handle);

/* Drops a reference and frees the controller at zero. NONE leaves the shared fallback alone. */
void __fastcall looping_sound_controller_release(long index);

/* Advances each pooled controller's random sequence by one step. */
void __fastcall looping_sound_controllers_update(void);

/* Allocates and initializes the shared pool of up to 128 playing loops and returns true if allocation succeeds. */
bool __fastcall looping_sounds_initialize(void);

/* Allocates the controller pool and a separate fallback in game state and returns true when both are available. */
bool __fastcall looping_sound_controllers_initialize(void);

/* Updates the Doppler shift for loops with this owner. Does nothing without sound or a matching controller. */
void __fastcall looping_sound_controller_update_source(
	long owner_handle, s_sound_source_location const *source);

/* Starts ready groups together. resuming_playback selects groups that were playing before a pause. Otherwise
   only newly ready groups start. */
void __fastcall looping_sound_controllers_synchronize(bool resuming_playback);

/* Finds the new leaf and cluster for each loop positioned in the world after a structure change. */
void __fastcall looping_sound_update_locations(void);

/* Updates the pitch scale and schedules detail sounds on the sound clock.
   Only a source update drops stale loops, selects pitch ranges and adjusts the gains of overlapping ranges. */
void __fastcall looping_sounds_update(bool sources_updated);

/* Fills in the channel settings and effects that one-shot sounds and looping tracks have in common.
   The caller clears the settings and effects before filling them in. The caller also sets the pitch,
   gain, speaker mode and controller. The sound class sets the speaker routing. A shared loop supplies
   its own four speaker gains. The effect takes the sound's age in whole seconds along with its scale
   and direction. */
void __fastcall sound_voice_build_channel_properties(
	short voice_index, s_looping_track_sound *sound, s_looping_channel_spatialization const *spatialization,
	s_looping_channel_properties *properties);

/* Feeds a track's voice one chunk at a time and updates its pitch, gain and effects.
   gain is in decibels and includes the listener mix and master volume. */
void __fastcall looping_sound_feed_voice(
	short voice_index, real gain, s_looping_channel_spatialization const *spatialization);

/* Starts, continues or ends a loop and returns true when the source can stop updating it.
   A definition index of NONE always returns true. The definition and source identifier select the loop.
   For a shared definition, sources positioned in the world or relative to a listener use the marked
   definition index in place of the source identifier.
   controller_owner_key groups tracks for synchronization. state is an e_looping_sound_request,
   flags are e_looping_sound_request_flag bits and sound_flags are e_sound_flag bits.
   When the loop begins to end, a nonzero fade_duration in seconds replaces the normal ending.
   Repeated end requests leave that choice alone. */
bool __fastcall looping_sound_start_or_continue(
	long definition_index, dword sound_flags, long identifier, long controller_owner_key,
	s_sound_source_location *source, long state, dword flags, real fade_duration);

/* Loops with the same owner share a controller, which lets their sounds start together.
   last_source_update_phase holds the low bit of the source update count from the last Doppler update.
   synch_count counts sounds the group still waits for. A sound normally leaves the count when it queues
   its first chunk or stops. A one-shot on a looping track leaves the count only when it stops.
   Each decrease clears synch_playback. At zero the group starts together at frame end and sets the flag again.
   On resuming after a pause only groups with the flag set and no sounds waiting restart. */
class c_synchronized_sound_group
{
public:
	short salt;
	byte reference_count : 7;
	byte last_source_update_phase : 1;
	byte synch_count : 7;
	byte synch_playback : 1;
	long owner_handle;
	dword generator_state;
	real doppler_pitches[k_sound_listener_count];	/* cents */

	void initialize(long owner_handle, dword seed, bool source_update_phase);
	void add_unstarted_sounds(long count);
	void update_listener_doppler(s_sound_source_location const *source, bool source_update_phase);
	inline char controller_add_reference(void)
	{
		return ++reference_count;
	}
};
CHECK_SIZE(c_synchronized_sound_group, 0x1c);

#endif
