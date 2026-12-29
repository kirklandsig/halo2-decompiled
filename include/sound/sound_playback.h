/* The sound system starts sounds from play requests and assigns voices to the ones a player can hear.
   A voice streams samples for one sound at a time. A permutation is one variation of a sound.
   A pitch range is a group of permutations. A chunk is a piece of a permutation that the sound cache loads and
   locks as one.
   Each frame the system follows the sources and listeners, queues more samples and adjusts the mix.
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
	_sound_start_failure_inaudible,	/* no first-range permutations, no listener or too quiet */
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
	_sound_stop_no_voice,	/* no voice, channel or required buffer available */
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

// The other voices that count against one voice limit. The definition group matches sound tag and channel type.
// The source subset requires owners and identical source callbacks. Object indices must
// match or same_source must accept the pair.
struct s_sound_voice_group
{
	short count;
	short voice_indices[k_maximum_matching_voices];
	short limit;
	bool started_this_tick;
	byte unknown25;
};

/* The groups for the two voice limits of a sound (sound_playback_count_matching_voices). */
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
   layout in s_looping_detail_request (looping_sounds.cpp). The flags select which optional fields to read. */
struct s_sound_play_state
{
	dword flags;	/* e_sound_play_state_flag */
	short sound_flags;	/* e_sound_flag */
	byte unknown06[2];
	long playback_flags;	/* initial bits of s_sound_playback_flags */
	s_sound_source_location location;
	long object_index;	/* object or looping sound that owns the source */
	long controller_owner_key;	/* key for an existing synchronized start controller */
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
	word has_distance_delay : 1;	/* Travel time delays voice assignment and skips source updates in playback. Effects still update. */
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
   storage as s_looping_track_sound. Times are in milliseconds on the sound clock.
   When a one-shot of a synchronized group queues its first chunk, one_shot_synch_count records how many sounds of the
   group still wait, including itself. It stays NONE without a group or with the fallback controller. Tracks use
   loop.synch_state, which stays at NONE for a separate one-shot that counts as waiting until it stops. */
struct s_sound_playback
{
	word identifier;	/* distinguishes successive uses of this pool slot */
	char state;	/* e_sound_playback_state */
	char one_shot_synch_count;	/* sounds of its group that still waited, or NONE */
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
	real pitch;	/* cents before source or track scaling and Doppler shift */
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

/* Playback voices (s_sound_voice in sound_playback.cpp) stream chunks. Several can share one positional buffer
   through g_sound_voice_pool. looping_sounds.h describes loops and controllers. */
extern s_sound_voice *g_sound_voices;
extern s_record_pool *g_sound_voice_pool;
extern void *g_looping_sounds;	/* pool of playing loops */
extern void *g_looping_sound_controllers;	/* pool of controllers, which start sounds together */
extern void *g_sound_playback_fallback_controller;	/* controller lookup for NONE */
extern void *g_sound_effects;	/* pool of s_sound_effect (sound_effect_playback.h) */

/* Limits value to the range from lower to upper. The lower bound is tested first. */
#define CLAMP_TO_RANGE(value, lower, upper) ((value) < (lower) ? (lower) : (value) > (upper) ? (upper) : (value))

/* Adds delta to current, but at most maximum in either direction. */
static inline void sound_apply_limited_delta(real *current, real delta, real maximum)
{
	*current += CLAMP_TO_RANGE(delta, 0.0f - maximum, maximum);
}

/* The playing sound (s_sound_playback) at an index. The caller supplies a live one. Its low half selects the slot. */
#define SOUND_PLAYBACK_GET(index) (&((s_sound_playback *)g_sound_sources->data)[(index) & k_record_pool_index_mask])

/* Returns the minimum distance in world units. Gain uses at least 0.001 world units.
   Normally distance gain stays at 1 through the minimum and falls to zero at the maximum.
   Bounds less than 0.0001 apart give a step at the maximum. Reversed bounds farther apart
   reverse the distance factor. Inverse distance still applies beyond the minimum.
   The cone and gain inversion can still change the position gain within the minimum distance.
   For both functions, pass an s_sound_source_location as an s_sound_location_overrides pointer.
   A location override wins, then the class if selected, then the tag's playback bounds. */
real __fastcall sound_get_minimum_distance(s_sound_location_overrides const *location, long definition_index);

/* Returns the listener range limit in world units.
   Gain inversion or extra nonspatial output can still make the sound audible. */
real __fastcall sound_get_maximum_distance(s_sound_location_overrides const *location, long definition_index);

/* Releases one user. The last release shuts down the driver, frees the cache pools
   and invalidates the source and voice pools. */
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

/* Counts another user. The first starts setup of the caches, voices, pools and driver.
   Even a failed setup counts. A retry requires the count to return to zero. */
void sound_system_initialize(void);

/* Drop the sound's lock on its current chunk if it holds one. */
void __fastcall sound_playback_release_reference(s_sound_playback *sound);

/* Reserves the first free standard voice buffer and returns its index or NONE. */
short __fastcall sound_voice_buffer_allocate(void);

/* Request the first chunk of the first permutation without waiting. Ignore NONE, a sound with
   no ranges or an empty first range. */
void __fastcall sound_definition_request_first_chunk(long definition_index);

/* Release the old chunk lock and record the new sound tag, range, permutation and chunk.
   Each index after the tag is relative to the preceding selection. */
void __fastcall sound_playback_set_chunk(
	long sound_index, long definition_index, short pitch_range_index, short permutation_index,
	short chunk_index);

/* Locks and records a chunk on the voice and offers it to the stream. The first starts
   the voice clock at zero. Later chunks replace and unlock the voice's old successor.
   The stream clears its last-chunk flag but locks and queues the chunk only if it has room.
   A full stream keeps its old successor while the voice records the new one. */
void __fastcall sound_voice_queue_chunk(
	short voice_index, s_sound_permutation const *permutation, short chunk_index);

/* Counts a start attempt and returns 1 if an active rate limit stage blocks it, otherwise 0.
   Attempts in quick succession can reach later stages. Each stage can name a pitch range of its own.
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

/* Fades out a one-shot linearly from its current fade gain after any detach callback.
   The NONE (-1) endpoint makes the fade last 301 ms from its first update.
   Ignores missing sounds and looping states. */
void __fastcall sound_playback_fade_out(long sound_index);

/* Fades one sound in and the other out using an e_sound_fade_curve.
   Existing fades continue from their current gains. A new fade in starts at silence.
   Either index may be NONE. The fade lasts duration seconds truncated to whole milliseconds
   plus 1 ms from the first update because the opposite endpoint is NONE (-1). */
void __fastcall sound_playbacks_crossfade(short curve, long fade_in_index, long fade_out_index, real duration);

/* Returns a voice to take over, or NONE. Starting at age zero, prefer an older sound
   once it reaches the incoming class's preemption time. A sound at an earlier rate limit
   stage than the incoming sound replaces the current choice regardless of age. */
short __fastcall sound_playback_choose_preempted_voice(
	long sound_index, short voice_count, short const *voice_indices);

/* Lists other voices matching the definition and channel type, the same-source subset
   and both class limits. definition.started_this_tick tells whether a voice in the subset
   started at this clock time. Leaves source.started_this_tick untouched. */
void __fastcall sound_playback_count_matching_voices(long sound_index, s_sound_voice_counts *counts);

/* Updates the leaf and cluster of world sounds and loops, active listeners and shared
   driver voices when the sound system is available. */
void sound_update_locations(void);

/* Fades between reverbs. Pass k_sound_environment_count requests. NONE skips a request.
   Each claims a free matching slot or else a free silent slot if available. Claimed slots
   fade in over the requested times, the rest out over their old times, at least 0.001 seconds. */
void __fastcall sound_environments_update(s_sound_environment const *requests);

/* Returns the local player who hears the sound, or NONE. For world sounds, tests only
   the nearest active listener for reachability and range. Columns use horizontal distance
   within their height. Forced audibility or extra nonspatial output skips the range test
   and allows fallback to the first local player. Other modes use that player at zero distance.
   Optional distance receives the nearest distance in world units even if unreachable,
   or sqrt(FLT_MAX) without a candidate. A failed range test gives FLT_MAX. */
long __stdcall sound_source_find_listener(
	s_sound_source_location const *source, real maximum_distance, real *distance);

/* Selects a listener and returns true if the sound passes the initial audibility checks.
   Checks availability, format, random skip and the first pitch range before writing listener_index.
   A listener is required. Estimated gain must exceed -64 dB unless the location forces audibility or adds nonspatial
   output. The rate limit and final gain can still prevent playback.
   Optional reason receives an e_sound_start_failure even on success. */
bool __fastcall sound_can_be_heard(
	s_sound_play_state *state, long tag_index, long *listener_index, long *reason);

/* Creates a sound for a listener and returns its index. Returns NONE if the adjusted random gain
   is at most -64 dB or the pool is full. Effect routing can change the request even if allocation fails.
   Uses the requested variation or picks a permutation in the range selected by rate limit
   stage, or by pitch for NONE. Requests the first chunk immediately.
   Travel time uses world distance, horizontal distance within a column's height or the
   square root of listener-relative distance. Only whole milliseconds over 100 delay the start.
   Unpositioned sounds, forced audibility and extra nonspatial output skip the delay. */
long __fastcall sound_playback_new(
	long tag_index, long listener_index, s_sound_play_state *state, long rate_limit_stage);

/* Starts a sound if audibility, rate limits, final gain and pool space allow. Returns its index or NONE.
   Can change the effect routing in the request even if allocation fails.
   The optional reason receives an e_sound_start_failure. An unavailable system leaves it untouched. */
long __fastcall sound_playback_start(long definition_index, s_sound_play_state *request, long *reason);

/* Enables playback with the map's sound globals and applies the mix. Resets the clock,
   master gain, ambiences, environments, listeners, effects and impulse IDs.
   The main menu allows more decoded WMA bytes per packet in the same buffer. */
void sound_system_reset_for_map(void);

/* Return the Doppler shift in cents from motion along the line between listener and source.
   Clamp the frequency ratio to the range from 1/8 to 4 before converting to cents. */
real __fastcall sound_listener_get_doppler_pitch(long listener_index, s_sound_position const *position);

/* Pauses or resumes streams whose class allows it and both impulse buffers, which repeat sound effect curves.
   Pause resets streams. Resume restarts them, synchronizes controllers and resets the last update time.
   Forget only clears the pause flag after a load. An unchanged flag means no action. */
void __fastcall sound_system_pause_or_resume(long request);

/* Stops all sounds in the _sound_plays_once state and deletes the sound effects if the system is initialized.
   This includes loop details and separate one-shots used for overlapping track starts and endings.
   Sounds in the looping playback states continue. */
void __fastcall sound_playbacks_stop_one_shots(void);

/* Keeps streams fed during waits such as loads once a running game goes more than a tick without an update.
   Advances the cache and, if playback is available, the sound clock. Sound updates and pause changes
   temporarily block this work through blocks_waiting_update. */
void __fastcall sound_system_update_while_waiting(void);

/* Stops all sounds and disables playback until the next map reset. If playback is available,
   unpaused and has sounds, allows 300 ms for a fade out. Only a running game advances the
   fade and feeds the streams during the wait. The fade can outlast the wait. */
void sound_system_fade_out_and_stop_all(void);

/* Places listeners at active local cameras during play. A vehicle seat can blend a following
   view toward the rider's head and facing. Inactive players lose their leaf and cluster
   but keep their listener flags. update_driver sends both environments to the driver. */
void __fastcall sound_listeners_update(bool update_driver);

/* Runs the sound system for a frame. When available, updates loops, voices, obstruction and output,
   and listeners during play. Resumes paused streams if game time is inactive or unpaused.
   A paused frame skips the sound clock update. The cache advances even with playback off. */
void __fastcall sound_system_update(void);

#endif
