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

#endif
