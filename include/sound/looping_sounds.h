/* Looping sounds combine repeating tracks with occasional detail sounds. Tracks follow the source.
   A controller can start them together and give them the same Doppler shift.
   sound_voice_build_channel_properties builds settings for both one-shot sounds and looping tracks. */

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
	/* Ends after the current permutation (variation of a sound) unless the track advances to another phase. */
	_looping_sound_plays_once_flag = 0x2,
	/* Starting it by tag calls looping_sound_fade_detached_sources. It requests a timed fade for the active
	   instance of each tag found on an ambient or detached music loop. */
	_looping_sound_fades_others_flag = 0x4,
	_looping_sound_stays_positioned_flag = 0x8,	/* also on the local player's own unit */
	_looping_sound_object_controller_flag = 0x10,	/* request the object's shared controller */
	_looping_sound_synchronized_flag = 0x20,	/* start looping voices together through a pooled controller */
	_looping_sound_no_positional_buffer_flag = 0x40,	/* the source can still have a position and distance */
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
	real period_lower;	/* random delay in seconds before a play attempt, including after a skip */
	real period_upper;
	byte unknown14[4];
	dword flags;	/* e_looping_detail_flag */
	real yaw_lower;	/* limits of the random offset. The angles are in radians, the distances in world units. */
	real yaw_upper;
	real pitch_lower;
	real pitch_upper;
	real distance_lower;
	real distance_upper;
};

// How a track passes from one sound to the next. Without a flag, the next sound follows on the same voice.
// With an overlaps flag, the start or end sound plays as a one-shot on a separate voice while the loop fades in or
// out. With the crossfades flag, a change of version can fade to a different loop sound or to silence.
// The track requests alternate_start_sound on the way to the alternate loop and alternate_transition_sound
// on the way back, each as a one-shot if present.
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
	real fade_in_duration;	/* seconds, as are the durations below */
	real fade_out_duration;
	s_tag_reference start_sound;
	s_tag_reference loop_sound;
	s_tag_reference end_sound;
	s_tag_reference alternate_loop_sound;
	s_tag_reference alternate_end_sound;
	/* Selects the speakers (e_sound_speaker_mode in sound_driver_channel_properties.h) for
	   c_sound_effects::add_source_mixbins. */
	short speaker_mode;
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
	real minimum_distance;	/* world units, unless the source overrides them */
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

/* Marks combined with an index to tell what kind of thing it names. Object owners use plain indices.
   Loops and effects can use marked indices. The shared and ambient marks go on the tag index of a loop, so that
   several sources with that tag use one playing loop. */
enum e_sound_owner_mark
{
	_sound_owner_looping_sound_mark = 0x2000,
	_sound_owner_effect_mark = 0x4000,
	_sound_owner_shared_tag_mark = 0x6000,
	_sound_owner_ambient_tag_mark = 0x8000
};

class c_looping_sound_control;
struct s_sound_source_location;
struct s_looping_track_sound;

/* How the listener hears a voice: its kinds of output, their gains, its share of the Doppler shift and its position.
   One-shots use this record too.
   If the source's spatialize callback returns true, its changes to the first five fields apply,
   along with the four speaker gains for shared loops. Gains are decibels stored as real bits
   except for linear position_gain. relative_position is in the listener's frame. */
struct s_sound_channel_spatialization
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
CHECK_SIZE(s_sound_channel_spatialization, 0x38);
CHECK_OFFSET(s_sound_channel_spatialization, position_gain, 0x18);
CHECK_OFFSET(s_sound_channel_spatialization, relative_position, 0x1c);
CHECK_OFFSET(s_sound_channel_spatialization, speaker_gains, 0x28);

struct s_driver_channel_properties;

/* Returns the indexed controller or the shared fallback for NONE. */
c_looping_sound_control *__fastcall looping_sound_controller_from_index(long index);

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

/* Updates the owner's Doppler shifts from the first source to call with a phase different from the last one
   handled, if sound and a controller are available. A world source sets a shift for each local user with a player.
   Other sources clear all shifts. The phase is the low bit of the source update count. A controller that misses
   one update skips the next as well. */
void __fastcall looping_sound_controller_update_source(
	long owner_handle, s_sound_source_location const *source);

/* Starts the active streams of each owned controller together once none of its sounds is waiting.
   On resume, only those of controllers with synch_playback set restart. At frame end, only controllers with it clear
   start and set the flag. */
void __fastcall looping_sound_controllers_synchronize(bool resuming_playback);

/* Finds the new leaf and cluster for each loop positioned in the world after a structure change. */
void __fastcall looping_sound_update_locations(void);

/* Updates the pitch scale and schedules detail sounds on the sound clock.
   Only a source update drops stale loops, selects pitch ranges and adjusts the gains of overlapping ranges. */
void __fastcall looping_sounds_update(bool sources_updated);

/* Builds channel settings and effects for one-shots and looping tracks. The caller clears both and sets pitch,
   gain, speaker mode and controller. The sound class sets routing. Shared loops supply four speaker gains.
   Effects use age in whole seconds, scale, position gain and position relative to the listener. */
void __fastcall sound_voice_build_channel_properties(
	short voice_index, s_looping_track_sound *sound, s_sound_channel_spatialization const *spatialization,
	s_driver_channel_properties *properties);

/* Feeds a voice one chunk at a time and updates pitch, gain and effects.
   gain in decibels includes fade and master volume, plus distance and direction for positioned
   sounds without positional output. spatialization supplies the separate output gains. */
void __fastcall looping_sound_feed_voice(
	short voice_index, real gain, s_sound_channel_spatialization const *spatialization);

/* Starts, continues or ends a loop. Returns true when the source can stop updating it or definition_index is NONE.
   The definition and source identifier select the loop. Shared spatial sources use the marked definition index
   as their identifier. controller_owner_key selects the controller when the loop is created. Later requests leave it.
   state is an e_looping_sound_request, flags are e_looping_sound_request_flag bits and sound_flags
   are e_sound_flag bits. Only the first end request can replace the normal ending with a nonzero
   fade_duration in seconds. */
bool __fastcall looping_sound_start_or_continue(
	long definition_index, dword sound_flags, long identifier, long controller_owner_key,
	s_sound_source_location *source, long state, dword flags, real fade_duration);

/* A controller can give the loops and sound effects of one owner a common start and Doppler shift.
   Looping tracks that request a controller also use its random seed.
   Without an owner or a free controller, the shared fallback skips Doppler updates and synchronization.
   last_source_update_phase records the low bit of the last source update count used for Doppler.
   synch_count counts sounds waiting for their first chunk or stop. Track one-shots count until stopped.
   Decreasing the count clears synch_playback. Increasing it leaves the flag alone.
   At zero, frame end starts all streams of a controller whose synch_playback is clear at once and sets it.
   Resume restarts the streams of controllers with it set and no sounds waiting. */
class c_looping_sound_control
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
	/* Counts one more user and returns the new count. */
	inline char controller_add_reference(void)
	{
		return ++reference_count;
	}
};
CHECK_SIZE(c_looping_sound_control, 0x1c);

#endif
