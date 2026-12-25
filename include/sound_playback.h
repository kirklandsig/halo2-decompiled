/* The sounds that play now (g_sound_sources), which sound_playback.cpp starts, updates and stops, and the
   state a sound is started from, which sound_play_request fills in. */
#ifndef SOUND_PLAYBACK_H
#define SOUND_PLAYBACK_H

#include "base_definitions.h"
#include "sound_sources.h"

/* What a sound that plays through a sound effect (sound_effect_playback.cpp) has after its marker: the
   effect, and the source that the sound had before. */
struct s_sound_effect_link
{
	long effect_index;
	s_sound_source_callbacks const *source;
};

struct s_sound_effect_marker
{
	s_sound_marker marker;
	s_sound_effect_link link;
};

/* These flags identify the optional fields supplied in s_sound_play_state. The masks 0x40 and
   0x200 select voice_effect_index and mixbin respectively. */
enum
{
	_sound_play_state_has_flags_bit = 0x2,
	_sound_play_state_has_object_bit = 0x8,
	_sound_play_state_has_effect_bit = 0x10,
	_sound_play_state_has_source_bit = 0x20,
	_sound_play_state_has_value8e_bit = 0x40,
	_sound_play_state_has_gain_bit = 0x80,
	_sound_play_state_has_platform_playback_bit = 0x100,
	_sound_play_state_has_value90_bit = 0x200,
	_sound_play_state_has_variants_bit = 0x400,
};

/* What a sound is started from. gain is in decibels. variant0 is the pitch range to play and variant1 the
   permutation in it. */
struct s_sound_play_state
{
	dword flags;
	short priority;
	byte unknown06[2];
	long playback_flags;
	s_sound_source_location location;
	long object_index;
	long effect_index;
	s_sound_source_callbacks const *source;
	union
	{
		s_sound_marker marker;
		s_sound_effect_marker effect_marker;
		byte source_data[0x30];
	};
	short source_data_size;
	short voice_effect_index;
	char mixbin;
	byte unknown91[3];
	real gain;
	long platform_playback;
	word variant0;
	word variant1;
};

/* The flags of a playing sound. has_distance_delay: it starts later because sound takes time to reach the
   listener. holds_reference: it keeps its chunk in the sound cache. source_updated: its source is gone and is
   not asked for the place any more. */
struct s_sound_playback_flags
{
	word has_distance_delay : 1;
	word holds_reference : 1;
	word flag2 : 1;
	word flag3 : 1;
	word flag4 : 1;
	word source_updated : 1;
	word unknown04 : 10;
};

/* Each entry in g_sound_sources holds a playing or pending sound. Bit 9 marks a started voice.
   Gain is in decibels, pitch in cents and time in milliseconds. Fades interpolate between linear
   gains before converting back to decibels. fade_curve selects linear (0) or square-root (1) timing. */
struct s_sound_playback
{
	word identifier;
	char state;
	char synch_count;
	union
	{
		word flags;
		struct
		{
			word flag0 : 1;
			word holds_reference : 1;
			word has_no_listener : 1;
			word transition_pending : 1;
			word waits_for_chunk : 1;
			word source_updated : 1;
			word stop_requested : 1;
			word fading : 1;
			word unknown04 : 8;
		};
	};
	short priority;
	long platform_playback;
	long definition_index;
	long object_index;
	s_sound_source_callbacks const *source;
	s_sound_source_location location;
	union
	{
		s_sound_marker marker;
		byte source_data[0x30];
	};
	long start_time;
	real pitch;
	real gain;
	dword seed;
	char pitch_range_index;
	char permutation_index;
	short chunk_index;
	char rate_limit_stage_index;
	char listener_index;
	short voice_effect_index;
	char mixbin;
	byte unknown_a5[3];
	long effect_index;
	short voice_index;
	short fade_curve;
	long fade_gain;	/* decibels, as the bits of a real */
	long fade_start_time;
	long fade_end_time;
};

/* Limits value to the range from lower to upper; lower is tested first. */
#define CLAMP_TO_RANGE(value, lower, upper) ((value) < (lower) ? (lower) : (value) > (upper) ? (upper) : (value))

/* Moves value by delta, but by no more than maximum in either direction. */
static inline void sound_apply_limited_delta(real *value, real delta, real maximum)
{
	*value += CLAMP_TO_RANGE(delta, 0.0f - maximum, maximum);
}

/* The playing sound with an index, of which the low 16 bits are its place in the array. */
#define SOUND_PLAYBACK_GET(index) (&((s_sound_playback *)g_sound_sources->data)[(index) & 0xffff])

struct s_sound;
struct s_sound_location_source;
struct s_sound_permutation;
struct s_looping_track_sound;
struct s_looping_voice_counts;
struct s_sound_environment;
struct s_looping_detail_request;
struct s_sound_voice;

/* The sound's own distance comes first, then that of the definition's class: the class of the sound
   classes tag if definition flag 0x400 is set, or else the class of the sound globals. */
real __fastcall sound_get_minimum_distance(s_sound const *sound, long definition_index);

real __fastcall sound_get_maximum_distance(s_sound const *sound, long definition_index);

/* Shuts down the sound driver and forgets the pools when the last user of the sound system is gone. */
void sound_system_dispose(void);

/* Tells whether a sound has a format that can be played and permutations to choose from. Type 2 needs the
   buffer of the WMA codec; the other types need format 1. */
long __fastcall sound_definition_can_play(long definition_index);

/* Sets the ambience that ducks the sound classes, or NONE. An ambience that comes back while it is still
   the previous one continues with the time since it ended; sound_class_apply_ducking relies on that. */
void __fastcall sound_set_ambience(long ambience_index);

/* Marks the stream of a voice as having no more chunks to come. */
void __fastcall sound_voice_mark_last_chunk(short voice_index);

/* A point uses its own position. A column uses the listener's height at the column's horizontal position.
   Other types leave the output unchanged. */
void __fastcall sound_source_get_position(
	s_sound_location_source const *source, long listener_index, point3f *position);

/* Marks a voice buffer of the sound driver as free again (see sound_channel_allocate). */
void __fastcall sound_channel_clear(short channel_index);

/* Fills the whole words that hold a number of bits with one byte value. */
void __fastcall bit_vector_fill(dword *vector, long count, byte value);

/* Allocates the sound system, its voices and pools, and starts the driver, the first time it is called. */
void sound_system_initialize(void);

/* Unlocks the cached chunk that a playing sound holds. */
void __fastcall sound_playback_release_reference(s_sound_playback *sound);

/* Takes a free voice buffer of the sound driver and marks it as used, or returns NONE. */
short __fastcall sound_channel_allocate(void);

/* Loads the first chunk of a sound's first permutation ahead of time. */
void __fastcall sound_definition_request_first_chunk(long definition_index);

/* Moves a playing sound to a chunk and unlocks the one it held. */
void __fastcall sound_playback_set_chunk(
	long sound_index, long definition_index, short pitch_range_index, short permutation_index,
	short chunk_index);

/* Queues a chunk on a voice's stream and locks it: as the current one if the voice has none, or else as
   the one to follow, in place of the chunk that was queued. */
void __fastcall sound_voice_queue_chunk(
	short voice_index, s_sound_permutation const *permutation, short chunk_index);

/* Returns true if the active stage blocks this start at the same or a lower stage. */
long __fastcall sound_definition_rate_limited(long definition_index, long *stage_index);

/* Asks the source of a playing sound where it is now. */
bool __fastcall sound_playback_update_source(
	long sound_index, s_sound_source_callbacks const *source, s_sound_playback_flags *flags);

long __stdcall sound_playback_request_chunk(s_looping_track_sound *track);

/* Returns the fade gain in decibels. */
long __fastcall sound_playback_get_fade_gain(long sound_index);

/* Takes a playing one-shot sound from its source and fades it out over 300 ms from where its fade is. */
void __fastcall sound_playback_fade_out(long sound_index);

/* Fades one playing sound in and another out over a duration in seconds, along a curve (0 linear in gain,
   1 its square root). Either sound can be NONE. A sound that is already fading goes on from its present
   gain. */
void __fastcall sound_playbacks_crossfade(short curve, long fade_in_index, long fade_out_index, real duration);

/* Chooses a voice to take over, or NONE. */
short __fastcall sound_playback_choose_preempted_voice(
	long sound_index, short count, short const *voice_indices);

/* Counts the other voices that play a sound's definition, and those of them from the same source, and gets
   the limits of its class. started_this_tick is set if one from the same source has only just started. */
void __fastcall sound_playback_count_matching_voices(long sound_index, s_looping_voice_counts *counts);

/* Finds again where in the structure bsp the playing sounds, listeners, driver voices and looping sounds
   are. The game calls it when it enters a structure bsp. */
void sound_update_locations(void);

/* Each request takes its matching unused slot or a faded-out slot if one is available. */
void __fastcall sound_environments_update(s_sound_environment const *requests);

/* Tests only the nearest active listener for a world sound. */
long __stdcall sound_source_find_listener(
	s_sound_source_location const *source, real maximum_distance, real *distance);

/* Tests playback and selects a listener. */
bool __fastcall sound_can_be_heard(
	s_sound_play_state *state, long tag_index, long *listener_index, long *reason);

/* Makes a playing sound from a play state, with the state's location, source and optional fields, and
   chooses its gain, pitch, pitch range and permutation. */
long __fastcall sound_playback_new(
	long tag_index, long listener_index, s_sound_play_state *state, long rate_limit_stage);

/* Reads the request as an s_sound_play_state and returns the new sound or NONE. */
long __fastcall sound_playback_start(long definition_index, s_looping_detail_request *request, long *reason);

/* Resets the sound system for a new map and enables it: the sound globals tag, the master fade, the clock,
   the ambiences, the environments, the listeners and the effects. */
void sound_system_reset_for_map(void);

/* The doppler shift of a sound for a listener, in cents, from the speeds of the listener and the sound
   along the line between them. Sound travels 111.5 world units per second, and the frequency ratio is
   kept between 1/8 and 4. */
real __fastcall sound_listener_get_doppler_pitch(long listener_index, s_sound_position const *position);

/* Zero pauses eligible voice streams and impulse sounds. One restarts the paused streams and impulses.
   Other values only clear the paused flag. A request that leaves the flag unchanged does nothing. */
void __fastcall sound_system_pause_or_resume(long value);

/* Deletes the sound effects and stops the one-shot sounds (state 0). The sounds of looping sounds go on. */
void __fastcall sound_playbacks_stop_one_shots(void);

/* Keeps the voices and streams going while the game waits, at most once in the time of a tick. */
void __fastcall sound_system_update_while_waiting(void);

/* Fades out every playing sound over 0.3 seconds, waits 300 milliseconds for that, then stops all sounds
   and disables the sound system until sound_system_reset_for_map. It does not fade while the system is
   paused. */
void sound_system_fade_out_and_stop_all(void);

/* Places each local listener at the camera and optionally updates the driver environments. */
void __fastcall sound_listeners_update(bool update_driver);

/* Runs the sound system for a frame: listeners, looping sounds, playing sounds, voices and driver. A
   paused system resumes here once the game time is no longer active or no longer paused. */
void __fastcall sound_system_update(void);

extern s_sound_voice *g_sound_voices;
extern void *g_looping_sounds;
extern s_record_pool *g_sound_voice_pool;
extern void *g_looping_sound_controllers;
extern void *g_sound_playback_fallback_controller;
extern void *g_sound_effects;

#endif
