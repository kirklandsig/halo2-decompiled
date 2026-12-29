/* Sets up a sound channel and updates its gain, routing, pitch and effects during playback.
   The effects include a filter, two oscillators and blocks of data for the sound processor. */

#ifndef SOUND_DRIVER_CHANNEL_PROPERTIES_H
#define SOUND_DRIVER_CHANNEL_PROPERTIES_H

#include "sound_driver_channels.h"
#include "layout_checks.h"

/* How the driver routes a channel's sound (routing_flags in s_driver_channel_properties).
   A mix bin is a destination for sound, such as a speaker or an effect input.
   Most channel routing flags come from the sound class. The caller sets _channel_direct_bins_requested_flag
   when either the class or the sound requests direct speaker bins. The driver ignores that flag.
   It uses _channel_direct_speaker_bins_flag, which comes from the class alone. */
enum e_channel_property_flag
{
	_channel_source_mixed_flag = 0x1,	/* the sound has a mix bin or a speaker mode of its own */
	_channel_equal_front_levels_flag = 0x2,	/* the front speakers get one level and the center its own */
	_channel_direct_bins_requested_flag = 0x4,
	_channel_direct_speaker_bins_flag = 0x8,	/* use the speakers' separate bins for direct output */
	_channel_split_sends_flag = 0x10,	/* use the mix's split front and rear levels, straight to the speakers */
	/* Four speaker gains replace voice and effect sends. Reverb uses their combined
	   level plus level_offset. A stereo sound has two reverb sends, each with
	   stereo_pair_gain_adjustment (sound_effect_sends.h) added.
	   Overall gain stays separate. */
	_channel_speaker_gains_flag = 0x20,
	_channel_unity_send_gain_flag = 0x40	/* use 0 dB in place of the mix's stereo send level */
};

/* The speakers that a channel uses in addition to its sends (speaker_mode in s_driver_channel_properties). */
enum e_sound_speaker_mode
{
	_sound_speakers_from_sends,	/* none beside the sends */
	_sound_speakers_front,
	_sound_speakers_rear,
	_sound_speakers_center
};

/* A send routes sound to a speaker or effect input. Bits 0 and 1 mark effect and voice
   levels. Bit 5 selects four speaker gains instead. Bits 2 through 6 copy channel flags,
   moving equal front levels from bit 1 to bit 2. */
enum e_sound_send_bit
{
	_sound_send_effects_bit,	/* level, level_offset and the left and right send gains are set */
	_sound_send_voice_bit,	/* voice_gain is set */
	_sound_send_equal_front_levels_bit,
	_sound_send_direct_speaker_bins_bit,
	_sound_send_split_bit,
	_sound_send_speaker_gains_bit,	/* speaker_gains are set */
	_sound_send_unity_gain_bit
};

/* Bit positions of channel flags copied to sends. */
enum e_channel_property_bit
{
	_channel_equal_front_levels_bit = 1,
	_channel_direct_speaker_bins_bit = 3,
	_channel_split_sends_bit = 4,
	_channel_speaker_gains_bit = 5,
	_channel_unity_send_gain_bit = 6
};

struct s_driver_channel_properties;

/* Holds a filter, two oscillators and effect blocks for the sound processor.
   The driver uses interpolation, normally the source scale, to blend filter and oscillator
   settings between bounds. Values outside 0 to 1 extend past those bounds. The driver adds
   a fixed offset and random variation starting at seed. It sets oscillators when a sound starts.
   sound_driver_channels.cpp reads this as s_sound_channel_parameters. */
struct s_looping_effect_playback
{
	dword seed;
	real interpolation;
	long unused_playback_words[2];  /* Cleared with the defaults and skipped by the driver. */
	void const *filter;
	void const *pitch_lfo;	/* low-frequency oscillator that varies the pitch */
	void const *combined_lfo;	/* the other oscillator, which varies the filter's cutoff and the volume */
	dword effect_words[k_sound_effect_word_count];
	dword effect_data_size;
};
CHECK_SIZE(s_looping_effect_playback, 0x420);
CHECK_OFFSET(s_looping_effect_playback, effect_data_size, 0x41c);
CHECK_OFFSET(s_looping_effect_playback, interpolation, 4);

/* Updates a channel's gain, routing, pitch and effects. Once the channel and driver are initialized,
   the driver skips overall gain changes below 0.1 dB and pitch changes below 1.5 device steps after clamping
   and truncating pitch. For a sound without a mix bin or speaker
   mode of its own, a left or right gain at least 0.1 dB away from 0 dB makes every update send the
   routing again.
   keep_pitch preserves pitch even on the first update. Passing NULL for effects preserves them. */
void __fastcall sound_driver_channel_update(
	long channel_index, s_driver_channel_properties const *properties,
	s_looping_effect_playback const *effects, bool keep_pitch);

/* Sets the channel's output voice, effects and 0.1-second release for a new sound.
   NONE selects no output buffer. NULL preserves the effects. Streams with a controller
   start paused so the controller can start them together. */
void __fastcall sound_driver_channel_prepare(
	long channel_index, s_driver_channel_properties const *properties,
	s_looping_effect_playback const *effects);

#endif
