/* Sets up a sound channel and updates its gain, routing, pitch and effects during playback.
   The effects include a filter, two oscillators and blocks of data for the sound processor. */

#ifndef SOUND_DRIVER_CHANNEL_PROPERTIES_H
#define SOUND_DRIVER_CHANNEL_PROPERTIES_H

#include "sound_driver_channels.h"
#include "layout_checks.h"

/* A mix bin is a destination for sound, such as a speaker or an effect input.
   Most channel routing flags come from the sound class. The caller sets _channel_direct_bins_requested_flag
   when either the class or the sound requests direct speaker bins. The driver ignores that flag.
   It uses _channel_direct_speaker_bins_flag, which comes from the class alone. */
enum e_channel_property_flag
{
	_channel_source_mixed_flag = 0x1,	/* the sound has a mix bin or a speaker mode of its own */
	_channel_equal_front_levels_flag = 0x2,
	_channel_direct_bins_requested_flag = 0x4,
	_channel_direct_speaker_bins_flag = 0x8,
	_channel_split_sends_flag = 0x10,
	/* The four speaker gains replace the separate voice and effect sends.
	   The driver combines these gains and adds level_offset to get the reverb level.
	   The sound's overall gain remains separate. */
	_channel_speaker_gains_flag = 0x20,
	_channel_unity_send_gain_flag = 0x40	/* use 0 dB in place of the mix's stereo send level */
};

/* A send routes sound to a speaker or an effect input. The first two bits tell which levels
   the driver supplies in s_sound_send_parameters. The remaining bits carry routing choices
   from e_channel_property_flag. The equal front levels flag moves from bit 1 to bit 2. */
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

/* The same flags of the properties by their number (e_channel_property_flag). */
enum e_channel_property_bit
{
	_channel_equal_front_levels_bit = 1,
	_channel_direct_speaker_bins_bit = 3,
	_channel_split_sends_bit = 4,
	_channel_speaker_gains_bit = 5,
	_channel_unity_send_gain_bit = 6
};

struct s_looping_channel_properties;

/* Holds a sound's filter, two oscillators and effect blocks for the sound processor.
   The driver uses interpolation, normally the source scale, to calculate each filter and
   oscillator setting from two bounds. Values outside 0 to 1 extend past those bounds.
   The driver then adds a fixed offset and a random variation. seed starts the random sequence.
   sound_driver_channels.cpp reads this record as s_sound_channel_parameters. */
struct s_looping_effect_playback
{
	dword seed;
	real interpolation;
	long unused_playback_words[2];  /* Cleared with the defaults and skipped by the driver. */
	void const *filter;
	void const *pitch_lfo;
	void const *combined_lfo;
	dword effect_words[k_sound_effect_word_count];
	dword effect_data_size;
};
CHECK_SIZE(s_looping_effect_playback, 0x420);
CHECK_OFFSET(s_looping_effect_playback, effect_data_size, 0x41c);
CHECK_OFFSET(s_looping_effect_playback, interpolation, 4);

/* Updates a channel's gain, routing, pitch and effects. Once both the channel and the driver are initialized,
   the driver skips stream gain changes below 0.1 dB and pitch changes below 1.5 device steps.
   When the source does not mix the sound itself, the test for rebuilding the sends uses zero
   as the reference for the left and right send gains. keep_pitch leaves the pitch alone even
   on the first update. Passing NULL for effects leaves the effects alone. */
void __fastcall sound_driver_channel_update(
	long channel_index, s_looping_channel_properties const *properties,
	s_looping_effect_playback const *effects, bool keep_pitch);

/* Gets a channel ready for a new sound: sets the output voice, the effects and a 0.1 second release. Streams
   with a controller are paused so that the controller can start them together. NONE for the voice selects no
   output buffer. */
void __fastcall sound_driver_channel_prepare(
	long channel_index, s_looping_channel_properties const *properties,
	s_looping_effect_playback const *effects);

#endif
