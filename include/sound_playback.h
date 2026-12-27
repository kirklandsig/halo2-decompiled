/* The sound system starts sounds from play requests and assigns voices to the ones a player can hear.
   A voice streams samples for one sound at a time. A permutation is one variation of a sound.
   Each frame it follows the sources and listeners, queues more samples and adjusts the mix.
   Start with s_sound_playback, a playing sound, sound_playback_start and sound_system_update. */

#ifndef SOUND_PLAYBACK_H
#define SOUND_PLAYBACK_H

#include "base_definitions.h"
#include "sound_level_constants.h"
#include "sound_sources.h"

enum
{
	k_maximum_sound_sources = 384,
	k_maximum_sound_voices = 128,
	k_maximum_matching_voices = 16,
	k_sound_listener_count = k_local_player_limit,	/* one for each local player */
	k_sound_environment_count = 2,	/* reverbs mixed at once */
	k_sound_fade_out_milliseconds = 300,
	k_sound_output_crossfade_milliseconds = 1000
};

/* Which optional fields playback can read from s_sound_play_state. */
enum e_sound_play_state_flag
{
	k_sound_play_state_common_flags = 0x5,	/* set on play requests, never tested */
	_sound_play_state_has_flags_flag = 0x2,	/* playback_flags */
	_sound_play_state_has_object_flag = 0x8,
	_sound_play_state_has_controller_flag = 0x10,	/* controller_owner_key */
	_sound_play_state_has_source_flag = 0x20,	/* source and source_data */
	_sound_play_state_has_requested_buffer_flag = 0x40,
	_sound_play_state_has_gain_flag = 0x80,
	_sound_play_state_has_platform_playback_flag = 0x100,
	_sound_play_state_has_mixbin_flag = 0x200,
	_sound_play_state_has_permutation_flag = 0x400	/* pitch_range_index and permutation_index */
};

/* Output requested by the play state and copied to the playing sound.
   A mix bin collects sound for a speaker or for further processing, such as reverb.
   See e_sound_mixbin in sound_mixbins.h. */
enum e_sound_flag
{
	_sound_flag_common = 0x1,	/* nothing reads it */
	_sound_flag_positional = 0x2,	/* requires a positional buffer */
	_sound_direct_bins_bit = 3,
	_sound_flag_direct_bins = 1 << _sound_direct_bins_bit	/* requests output directly to the speaker mix bins.
	   Only the sound class enables this routing. The request alone sets a flag the driver ignores. */
};

/* A one-shot sound or the current phase of a looping track. */
enum e_sound_playback_state
{
	_sound_plays_once,	/* includes detail sounds played over a loop */
	_sound_plays_loop_start,
	_sound_plays_loop,
	_sound_plays_loop_end,
	_sound_plays_loop_last_chunks,	/* no more chunks to queue */
	k_sound_looping_state_mask = (1 << _sound_plays_loop_start) | (1 << _sound_plays_loop) |
		(1 << _sound_plays_loop_end) | (1 << _sound_plays_loop_last_chunks)
};

/* Bit numbers used to test or change s_sound_playback_flags. */
enum e_sound_playback_bit
{
	_sound_playback_transition_pending_bit = 3,
	_sound_playback_waits_for_chunk_bit = 4,
	_sound_playback_stop_requested_bit = 6,
	_sound_playback_fading_bit = 7,
	_sound_playback_channel_initialized_bit = 9
};

/* Why a sound did not start (sound_can_be_heard, sound_playback_start). */
enum e_sound_start_failure
{
	_sound_start_failure_none,
	_sound_start_failure_skipped,	/* the random skip test rejected it */
	_sound_start_failure_rate_limited,
	_sound_start_failure_not_created,	/* final gain too low or sound pool full */
	_sound_start_failure_inaudible,	/* no permutations, no listener or too quiet */
	_sound_start_failure_unavailable	/* the sound system is off, or the format cannot be played */
};

/* Why a sound stops (sound_playback_stop, s_sound_source_callbacks.stop). */
enum e_sound_stop_reason
{
	_sound_stop_none,
	_sound_stop_detached,	/* the effect ends and the sound continues */
	_sound_stop_finished,
	_sound_stop_source_lost,
	_sound_stop_faded_out,
	_sound_stop_source_voice_limit,
	_sound_stop_definition_voice_limit,
	_sound_stop_no_voice,
	_sound_stop_pitch_range_left,
	_sound_stop_outranked,	/* a higher ranked sound takes its voice */
	_sound_stop_group_dropped,	/* bulk stop, including cleanup after a load */
	_sound_stop_replaced_on_object = 13,
	_sound_stop_data_missing,
	_sound_stop_later_rate_limit_stage
};

/* Fades interpolate linear gain. The fraction runs from zero to one for a fade in and from
   one to zero for a fade out. The square root curve takes the square root of that fraction. */
enum e_sound_fade_curve
{
	_sound_fade_linear,
	_sound_fade_square_root
};

/* A voice can mix plain and positioned output. */
enum e_sound_output_flag
{
	_sound_output_plain_flag = 0x1,
	_sound_output_positional_flag = 0x2,
	_sound_output_speaker_gains_flag = 0x10	/* separate gains for the four corner speakers */
};

/* How to handle streams and impulses when the pause state changes. */
enum e_sound_pause_request
{
	_sound_pause_request_pause,
	_sound_pause_request_resume,
	_sound_pause_request_forget	/* clear pause after a load without restarting streams */
};

// A group counts voices against one limit. The definition group includes voices playing the same sound tag.
// The source group includes only those with owners and the same source callbacks as the new sound.
// Their object indices must match or the same_source callback must accept the pair.
struct s_sound_voice_group
{
	short count;
	short voice_indices[k_maximum_matching_voices];
	short limit;
	bool started_this_tick;
	byte unknown25;
};

/* The other voices that count against the two voice limits of a sound (sound_playback_count_matching_voices). */
struct s_sound_voice_counts
{
	s_sound_voice_group definition;
	s_sound_voice_group source;
};

CHECK_SIZE(s_sound_voice_group, 0x26);
CHECK_SIZE(s_sound_voice_counts, 0x4c);

struct s_sound_location_overrides;
struct s_sound_location_source;
struct s_looping_track_sound;
struct s_sound_environment;
struct s_looping_detail_request;
struct s_sound_voice;

/* When an effect takes over a sound, the marker keeps the effect index and the original callbacks. */
struct s_sound_effect_link
{
	long effect_index;
	s_sound_source_callbacks const *source;	/* NULL if the sound had no source */
};

/* The extended marker fits in the source data of both the request and the playing sound. */
struct s_sound_effect_marker
{
	s_sound_marker marker;
	s_sound_effect_link link;
};
CHECK_SIZE(s_sound_effect_marker, 0x30);

/* What playback needs to start a sound. sound_play_request and sound effects fill this in. Loop details use the same
   layout in s_looping_detail_request. The flags select which optional fields to read. */
struct s_sound_play_state
{
	dword flags;	/* e_sound_play_state_flag */
	short sound_flags;	/* e_sound_flag */
	byte unknown06[2];
	long playback_flags;	/* initial bits of s_sound_playback_flags */
	s_sound_source_location location;
	long object_index;	/* object or looping sound that owns the source */
	long controller_owner_key;	/* groups sounds that start together */
	s_sound_source_callbacks const *source;
	union
	{
		s_sound_marker marker;
		s_sound_effect_marker effect_marker;
		byte source_data[sizeof(s_sound_effect_marker)];
	};
	short source_data_size;	/* bytes to copy, capped at the size of source_data */
	short requested_buffer_index;	/* requested driver buffer, which must be idle */
	char mixbin;	/* e_sound_mixbin */
	byte unknown91[3];
	real gain;	/* extra decibels, zero if omitted */
	long platform_playback;	/* NONE uses the sound tag's settings */
	word pitch_range_index;	/* within the sound */
	word permutation_index;	/* within the pitch range */
};
CHECK_SIZE(s_sound_play_state, 0xa0);

/* Playback updates these flags as the sound waits for data, gets a voice and ends. */
struct s_sound_playback_flags
{
	word has_distance_delay : 1;	/* travel time postpones the start and prevents source updates */
	word holds_reference : 1;	/* the sound has a lock on its current cache entry */
	word has_no_listener : 1;	/* fading out after losing the listener */
	word transition_pending : 1;	/* a one-shot or loop has selected its next chunk but has yet to queue it */
	word waits_for_chunk : 1;	/* wait even if the class normally drops a late start */
	word source_lost : 1;
	word stop_requested : 1;	/* let the queued chunks finish */
	word fading : 1;
	word unknown04_8 : 1;
	word channel_initialized : 1;
	word unknown04_10 : 6;
};
CHECK_SIZE(s_sound_playback_flags, 0x2);

/* Each slot in g_sound_sources holds a pending or playing sound. Looping tracks use the same
   storage as s_looping_track_sound. Times are in milliseconds on the sound clock. */
struct s_sound_playback
{
	word identifier;	/* distinguishes successive uses of this pool slot */
	char state;	/* e_sound_playback_state */
	char synch_count;	/* A one-shot with its own controller index records how many sounds still wait when
				   it queues its first chunk, including itself. NONE means it has no count.
				   Tracks keep their count in loop.synch_state in s_looping_track_sound.
				   A track start or ending that plays once leaves that count at NONE. */
	union
	{
		word flags;
		s_sound_playback_flags playback_flags;
	};
	short sound_flags;	/* e_sound_flag */
	long platform_playback;	/* NONE uses the sound tag's settings */
	long definition_index;	/* sound tag */
	long object_index;	/* object, loop or NONE */
	s_sound_source_callbacks const *source;	/* NULL for no callbacks */
	s_sound_source_location location;
	union
	{
		s_sound_marker marker;
		byte source_data[sizeof(s_sound_effect_marker)];	/* also holds track links or a detail offset */
	};
	long start_time;	/* arrival or voice assignment time, NONE after a load */
	real pitch;	/* cents before source scale and Doppler shift */
	real gain;	/* decibels before source and output gains */
	dword seed;	/* random variations in the channel effects */
	char pitch_range_index;	/* within the sound */
	char permutation_index;	/* within the pitch range */
	short chunk_index;	/* selected chunk within the permutation. The voice can still be playing an earlier chunk. */
	char rate_limit_stage_index;	/* NONE for an unrestricted one-shot */
	char listener_index;	/* last selected local player */
	short requested_buffer_index;	/* NONE lets playback choose */
	char mixbin;	/* NONE for default routing */
	byte unknown_a5[3];
	long one_shot_controller_index;	/* synchronization group or NONE. Tracks keep theirs in source_data. */
	short voice_index;	/* NONE until a voice is assigned */
	short fade_curve;	/* e_sound_fade_curve */
	long fade_gain;	/* starting decibels as real bits */

	/* If either endpoint is NONE, first use adds the current time plus one millisecond to both.
	   NONE thus becomes the current time. A later start than end means a fade out. */
	long fade_start_time;
	long fade_end_time;
};
CHECK_SIZE(s_sound_playback, 0xbc);
CHECK_OFFSET(s_sound_playback, source_data, 0x5c);

/* Playback voices stream chunks. Several can share one positional buffer through g_sound_voice_pool. */
extern s_sound_voice *g_sound_voices;
extern s_record_pool *g_sound_voice_pool;
extern void *g_looping_sounds;
extern void *g_looping_sound_controllers;
extern void *g_sound_playback_fallback_controller;	/* controller lookup for NONE */
extern void *g_sound_effects;

/* Limits value to the range from lower to upper. The lower bound is tested first. */
#define CLAMP_TO_RANGE(value, lower, upper) ((value) < (lower) ? (lower) : (value) > (upper) ? (upper) : (value))

/* Adds delta to current, but at most maximum in either direction. */
static inline void sound_apply_limited_delta(real *current, real delta, real maximum)
{
	*current += CLAMP_TO_RANGE(delta, 0.0f - maximum, maximum);
}

/* The playing sound (s_sound_playback) at an index. The caller supplies a live one. Its low half selects the slot. */
#define SOUND_PLAYBACK_GET(index) (&((s_sound_playback *)g_sound_sources->data)[(index) & k_record_pool_index_mask])

/* Returns the minimum distance in world units. The distance gain stays at 1 up to this distance.
   Playback uses at least 0.001 world units for this calculation. Direction and gain inversion
   can still change the result.
   Both distance functions take the address of an s_sound_source_location as an
   s_sound_location_overrides pointer. They read the flags at the start of the location
   and the distances near its end.
   Both use the location override first, then the class if the sound tag selects it for
   that distance, and otherwise the tag's playback bounds. */
real __fastcall sound_get_minimum_distance(s_sound_location_overrides const *location, long definition_index);

/* Returns the distance in world units at which the distance gain falls to zero.
   Gain inversion or additional output without a position can still make the sound audible. */
real __fastcall sound_get_maximum_distance(s_sound_location_overrides const *location, long definition_index);

/* Release one user of the sound system. The last release shuts down the driver and clears the pools. */
void sound_system_dispose(void);

/* Return 1 if the first range has a permutation and the format can play, otherwise 0.
   WMA needs a decoder buffer. Other channel types require packed samples. */
long __fastcall sound_definition_can_play(long definition_index);

/* Select the ambience (e_sound_ambience), such as a cutscene, that lowers class volumes, or NONE. Repeating the
   selection does nothing.
   Returning to the previous ambience reuses the time since it ended. */
void __fastcall sound_set_ambience(long ambience_index);

/* Tell the driver that no more chunks will follow on this voice's stream. */
void __fastcall sound_voice_mark_last_chunk(short voice_index);

/* Gets the point from which a listener hears a sound. Pass the address of an
   s_sound_source_location as an s_sound_location_source pointer.
   A point uses its own position. A column uses its horizontal position at the listener's height.
   Other distance modes leave position untouched. */
void __fastcall sound_source_get_position(
	s_sound_location_source const *source, long listener_index, point3f *position);

/* Release a driver voice buffer allocated by sound_voice_buffer_allocate. NONE does nothing. */
void __fastcall sound_voice_buffer_free(short buffer_index);

/* Repeat fill_byte across every 32-bit word covering bit_count bits, including the unused final bits. */
void __fastcall bit_vector_fill(dword *vector, long bit_count, byte fill_byte);

/* Count another user. The first call allocates the caches, voices and pools and starts the driver. */
void sound_system_initialize(void);

/* Drop the sound's lock on its current chunk if it holds one. */
void __fastcall sound_playback_release_reference(s_sound_playback *sound);

/* Reserve the first available unused driver voice buffer. Return its index or NONE. */
short __fastcall sound_voice_buffer_allocate(void);

/* Request the first chunk of the first permutation without waiting. Ignore NONE, a sound with
   no ranges or an empty first range. */
void __fastcall sound_definition_request_first_chunk(long definition_index);

/* Release the old chunk lock and record the new sound tag, range, permutation and chunk.
   Each index after the tag is relative to the preceding selection. */
void __fastcall sound_playback_set_chunk(
	long sound_index, long definition_index, short pitch_range_index, short permutation_index,
	short chunk_index);

/* Locks a chunk of the permutation, hands it to the driver's stream and records it on the voice. The first chunk
   starts the voice's playback clock at zero. A later chunk takes the place of the successor that the voice has
   recorded and releases its lock. The stream takes the chunk only if it has room. When it is full, it keeps the old
   successor. */
void __fastcall sound_voice_queue_chunk(
	short voice_index, s_sound_permutation const *permutation, short chunk_index);

/* Counts a start attempt and returns 1 if an active rate limit stage blocks it, otherwise 0.
   Writes the selected stage, or NONE for an unrestricted sound. Even a blocked start updates the counters.
   An allowed start with a rate limit activates its stage before playback tries to allocate a sound. */
long __fastcall sound_definition_rate_limited(long definition_index, long *stage_index);

/* Updates the sound's location from its source and returns true if playback may continue.
   A NULL source or a successful update returns true. A non-NULL source must supply update.
   A failed update sets source_lost in flags and returns false unless the class lets a one-shot continue. */
bool __fastcall sound_playback_update_source(
	long sound_index, s_sound_source_callbacks const *source, s_sound_playback_flags *flags);

/* Requests the current chunk and returns 1 when the read finishes, even for a short read, otherwise 0.
   Accepts a track or a one-shot. Holds a lock while the chunk is loading or loaded. */
long __stdcall sound_playback_request_chunk(s_looping_track_sound *playing_sound);

/* Return the current fade in decibels as real bits, clamped to -64 through 0. No fade gives zero.
   The first call converts relative endpoints to sound clock times. */
long __fastcall sound_playback_get_fade_gain(long sound_index);

/* Fades out a sound that plays once. Calls its detach callback if present and starts a linear fade
   from the current fade gain. The offset is k_sound_fade_out_milliseconds. The first fade update
   puts the endpoints one millisecond farther apart. Ignores missing sounds and looping states. */
void __fastcall sound_playback_fade_out(long sound_index);

/* Fade one sound in and the other out over duration seconds using an e_sound_fade_curve.
   Either index may be NONE. Continue any existing fade from its current gain. */
void __fastcall sound_playbacks_crossfade(short curve, long fade_in_index, long fade_out_index, real duration);

/* Return a voice to take over, or NONE. Prefer an older sound once it reaches the class's
   preemption time. A sound at an earlier rate limit stage than the incoming sound takes the
   current candidate's place regardless of age. */
short __fastcall sound_playback_choose_preempted_voice(
	long sound_index, short voice_count, short const *voice_indices);

/* List other voices playing the same definition and the subset from the same source, with both
   class limits. Set definition.started_this_tick if a voice in that subset started at this clock time. */
void __fastcall sound_playback_count_matching_voices(long sound_index, s_sound_voice_counts *counts);

/* Finds again in which leaf and cluster of the level the world sounds, active listeners, driver voices and loops are.
   Does nothing while the sound system is unavailable. */
void sound_update_locations(void);

/* Fades between the reverbs that the listener hears. requests has k_sound_environment_count wanted ones. NONE is
   skipped. A request reuses a matching slot or a silent one if available.
   Claimed slots fade in and the rest fade out by their transition times in seconds. */
void __fastcall sound_environments_update(s_sound_environment const *requests);

/* Chooses the local player who hears a sound. Tests only the nearest active listener for a world sound. Returns NONE
   if unreachable or out of range. Forced audibility and extra nonspatial output bypass the range test and allow
   fallback to the first local player. Other spatial modes use the first local player at zero distance.
   Optional distance receives the nearest distance in world units even if that listener is unreachable.
   A failed range test gives FLT_MAX. If no listener supplies a distance and the range test is
   bypassed, the result is sqrt(FLT_MAX), even when the first local player takes the sound. */
long __stdcall sound_source_find_listener(
	s_sound_source_location const *source, real maximum_distance, real *distance);

/* Selects a listener and returns true if the sound passes the initial audibility checks.
   Checks availability, format, random skip and the first pitch range before writing listener_index.
   A listener is required. Estimated gain must exceed -64 dB unless the location forces audibility or adds nonspatial
   output. The rate limit and final gain can still prevent playback.
   Optional reason receives an e_sound_start_failure even on success. */
bool __fastcall sound_can_be_heard(
	s_sound_play_state *state, long tag_index, long *listener_index, long *reason);

/* Creates a playing sound for a listener. Returns NONE if the randomized gain after adjustments is at most -64 dB or
   the pool is full.
   Otherwise selects the requested variation or chooses by rate limit stage (by pitch for NONE).
   For a world sound, the delay uses the distance to the listener. For a listener-relative sound,
   it uses the square root of that distance. A sound without a position has no delay.
   Only delays over 100 ms postpone the start. Forced audibility or added nonspatial output skips
   the delay. Requests the first chunk immediately and returns the sound index. */
long __fastcall sound_playback_new(
	long tag_index, long listener_index, s_sound_play_state *state, long rate_limit_stage);

/* Starts a sound if a player can hear it and its rate limit allows it. Returns the new sound index or NONE.
   Treats the request as an s_sound_play_state and can change its effect routing even if allocation fails.
   The optional reason receives an e_sound_start_failure. An unavailable system leaves it untouched. */
long __fastcall sound_playback_start(long definition_index, s_looping_detail_request *request, long *reason);

/* Enable playback with the map's sound globals. Reset the clock, master gain, ambiences,
   environments, listeners and effects. The main menu gets a larger WMA output buffer. */
void sound_system_reset_for_map(void);

/* Return the Doppler shift in cents from motion along the line between listener and source.
   Clamp the frequency ratio to the range from 1/8 to 4 before converting to cents. */
real __fastcall sound_listener_get_doppler_pitch(long listener_index, s_sound_position const *position);

/* Pauses or resumes streams whose sound class allows a pause and both impulse buffers,
   which repeat sound effect curves. The forget request just clears the pause flag after a load
   (e_sound_pause_request). A request that leaves the flag unchanged does nothing. */
void __fastcall sound_system_pause_or_resume(long request);

/* Stops all sounds in the _sound_plays_once state and deletes the sound effects if the system is initialized.
   This includes loop details and separate one-shots used for overlapping track starts and endings.
   Sounds in the looping playback states continue. */
void __fastcall sound_playbacks_stop_one_shots(void);

/* Keeps the streams fed while the game waits, for example for a load. If a running game waits longer than one tick
   since the last update, services the cache and feeds available streams.
   Skips this work while blocks_waiting_update is set. Updates and pause changes set this flag.
   A frame that resumes playback clears it as soon as the streams restart. */
void __fastcall sound_system_update_while_waiting(void);

/* Stops all sounds and disables playback until the next map reset. If playback is available,
   unpaused and has sounds, requests a fade out and waits 300 ms first.
   Only a running game advances the fade and feeds the streams during the wait. */
void sound_system_fade_out_and_stop_all(void);

/* Places the listeners at the local cameras during a running game. A vehicle seat can blend a following view toward
   the rider's head and facing. update_driver also sends both environments to the driver. */
void __fastcall sound_listeners_update(bool update_driver);

/* Runs the sound system for a frame. When available, updates listeners, loops, voices, obstruction and output.
   Resumes paused streams if game time is inactive or unpaused.
   Advances the sound cache frame even when playback is off. */
void __fastcall sound_system_update(void);

#endif
