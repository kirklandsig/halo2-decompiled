// @flags /O2 /arch:SSE /Gr
/* Sets up a channel for a sound and updates its gain, routing, pitch and effects while it plays.
   A channel is one of the driver's streams to the sound device. Its routing is the list of mix bins it plays into.
   A mix bin collects sound for a speaker or an effect, and a send is the share of a sound that goes to one bin.
   Start with sound_driver_channel_prepare at the end of the file. It calls sound_driver_channel_update
   to send the initial settings. Playback calls sound_driver_channel_update itself for later changes. */

#include "bit_vector.h"
#include "base_definitions.h"
#include "sound_driver.h"
#include "sound_mixbins.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "sound_driver_channel_properties.h"
#include "sound_driver_channels.h"
#include "sound_permutation_timing.h"
#include "sound_speaker_gains.h"
#include "layout_checks.h"
#include "value_limits.h"

#define k_level_change_db 0.1f
#define k_pitch_change_steps 1.5f
/* The pitch is held between almost eight octaves below 48000 Hz and two above, at 4096 steps to an octave. */
#define k_minimum_pitch_steps -32767.0f
#define k_maximum_pitch_steps 8191.0f
#define k_decibels_per_decade 20.0f
#define k_decades_per_decibel 0.05f
#define k_natural_log_of_ten 2.3025851f

/* How a channel plays its sound: the gain in decibels, the pitch in cents (1,200 per octave) relative to the
   recording, and the mix bin, speaker mode and routing flags that tell the driver where to send it.
   This is the start of s_driver_channel_properties in looping_sounds.cpp, with the gains as s_decibels.
   The effect playback that follows it there comes to the driver as a parameter of its own. */
struct s_driver_channel_properties
{
	dword unknown00;	/* the callers clear it and nothing reads it */
	long sample_rate_index;	/* e_sound_sample_rate */
	real pitch;
	s_decibels gain;
	short sound_class;
	short mixbin;
	s_decibels level_offset;	/* for the reverb, from the sound class */
	s_decibels nonspatial_gain;	/* output without a position */
	s_decibels left_gain;	/* of the output without a position, on top of nonspatial_gain */
	s_decibels right_gain;
	short output_voice_index;	/* index in the driver's voices array, or NONE for no output voice */
	byte unknown26[2];
	s_decibels voice_gain;	/* output that the voice places around the listener */
	long controller_index;	/* groups sounds that start together, or NONE */
	union
	{
		dword routing_flags;	/* e_channel_property_flag */
		struct
		{
			dword source_mixed : 1;
			dword other_flags : 31;
		};
	};
	short speaker_mode;	/* e_sound_speaker_mode */
	byte unknown36[2];
	s_decibels speaker_gains[k_sound_corner_speaker_count];
};
CHECK_OFFSET(s_driver_channel_properties, output_voice_index, 0x24);
CHECK_OFFSET(s_driver_channel_properties, speaker_gains, 0x38);

enum
{
	/* Masks for the flags of s_sound_channel, which are set through their byte to match the original's code. */
	_channel_initialized_flag = 0x1,
	_channel_prepared_flag = 0x10,	/* nothing reads it */
	_channel_is_source_mixed_flag = 0x20
};

/* A channel of the driver, the same record as s_sound_stream (sound_stream_codecs.h). This layout has the last levels
   sent to the device as decibels, and a name for each flag. */
struct s_sound_channel
{
	byte voice_index;	/* k_sound_driver_no_voice without an output voice */
	char state : 3;	/* e_sound_stream_state */
	char channel_type : 3;	/* e_sound_channel_type, mono or stereo */
	char unknown01_6 : 2;
	char chunk_count : 3;
	char started_count : 3;
	char unknown02_6 : 2;
	union
	{
		byte flags;
		struct
		{
			byte is_initialized : 1;	/* has had the first settings of its sound */
			byte unknown03_1 : 1;
			byte flushing : 1;
			byte is_last_chunk : 1;
			byte prepared : 1;
			byte source_mixed : 1;
			byte unknown03_6 : 2;
		};
	};
	byte last_interpolation[4];
	long pitch;	/* device steps */
	s_decibels gain;
	s_decibels nonspatial_gain;
	s_decibels voice_gain;
	s_decibels level_offset;
	s_sound_chunk *chunks[k_maximum_stream_chunks];
	IDirectSoundStream *stream;
	long controller_index;
	long offset;	/* bytes to skip at the start of the next ADPCM chunk */
	c_sound_stream_codec *codec;
};

CHECK_OFFSET(s_sound_channel, flags, 3);
CHECK_OFFSET(s_sound_channel, pitch, 8);
CHECK_LAYOUT(sizeof(s_sound_channel) == sizeof(s_sound_stream));

/* The channels' view of c_sound_effects (sound_effect_sends.h), which turns the levels of a sound into a list of mix
   bins. This file calls only the last four methods. The first three hold their places in the table of virtual methods.
   add_sends uses all four corner speaker gains regardless of its surround argument. */
class c_channel_effects_view
{
public:
	virtual void initialize(void *settings, void *buffers, bool rear) = 0;
	virtual void dispose() = 0;
	virtual void set_i3dl2(void *parameters, long unused_surround) = 0;
	virtual void add_effect_sends(s_sound_send_parameters *parameters, bool rear, long channel_type, s_mixbin_settings *mixbins) = 0;
	virtual void add_send(long mixbin, long channel_type, s_decibels gain, s_mixbin_settings *mixbins) = 0;
	virtual void add_source_mixbins(s_driver_channel_properties const *source, bool rear, long channel_type, s_mixbin_settings *mixbins) = 0;
	virtual void add_sends(s_sound_send_parameters *parameters, bool unused_surround, long channel_type, s_mixbin_settings *mixbins) = 0;
};

/* Silence for a gain below the floor; a second constant beside g_sound_silence_db, to match the original's code. */
extern s_decibel_constant const g_sound_driver_channel_silence = { k_sound_silence_db };

#define CHANNEL_EFFECTS() ((c_channel_effects_view *)SOUND_DRIVER_GLOBALS->effects)

/* Returns the absolute change in decibels. Unlike decibels_change below, this form takes the
   previous level first and passes the difference straight to fabs. */
PRIVATE inline real decibels_distance(real previous, real requested)
{
	return (real)fabs(requested - previous);
}

/* Returns the absolute difference between two levels in decibels. The difference is stored
   in a variable first to match the original's code. */
PRIVATE inline real decibels_change(real requested, real previous)
{
	real difference = requested - previous;

	return (real)fabs(difference);
}

/* Returns the gain clamped to the range from silence (-64 decibels) to full gain (0 decibels). */
PRIVATE inline s_decibels decibels_pin(s_decibels decibels)
{
	if (decibels.value < k_sound_silence_db)
		decibels = s_decibels(k_sound_silence_dword);
	else if (decibels.value > 0.0f)
		decibels = s_decibels(0ul);
	return decibels;
}

// Converts decibels, held between silence and 0, to a linear gain. The conversions of this file pass levels as
// s_decibels by value, as the channel update needs them for the four speakers.
PRIVATE inline real decibels_to_gain(s_decibels decibels)
{
	s_decibels pinned = decibels_pin(decibels);
	real scaled = pinned.value * k_decades_per_decibel;

	return (real)exp(scaled * k_natural_log_of_ten);
}

// Converts linear gain to decibels, clamped to silence (-64 dB) through 0 dB.
PRIVATE inline s_decibels gain_to_decibels(real gain)
{
	real clamped = gain < 0.0f ? 0.0f : (gain > 1.0f ? 1.0f : gain);
	real level_db;
	real decibels;

	if (gain > 0.0f && (level_db = (real)(k_decibels_per_decade * log10(clamped)),
		!(level_db < k_sound_silence_db)))
		decibels = level_db > 0.0f ? 0.0f : level_db;
	else
		decibels = k_sound_silence_db;
	return decibels_pin(decibels);
}

/* Updates a channel's gain, routing, pitch and effects. Once the channel and the driver are initialized, it sends
   the overall gain only if it changes by at least 0.1 dB. Pitch must change by at least 1.5 device steps. The pitch is
   clamped and truncated to whole steps first, so a pitch must move by two steps. keep_pitch leaves the pitch alone even on
   the first update.
   The output voice of a sound is a buffer that places it around the listener. The driver can add extra voices after
   the standard ones, for the program on the sound processor. They take the gain through an input mix bin, the others
   through the volume of the stream. Without separate speaker gains, an extra voice needs both its 3D buffer
   for positioning and its submix for effect sends. sound_effects_image.cpp adds one without a 3D buffer, but leaves
   the index by which a sound would ask for it at NONE. */
// @retail 0x21fa80
void sound_driver_channel_update(long channel_index, s_driver_channel_properties const *properties,
	s_looping_effect_playback const *effects, bool keep_pitch)
{
	s_sound_channel *channel = (s_sound_channel *)&SOUND_DRIVER_GLOBALS->channels[channel_index];
	bool force_update = !channel->is_initialized || !SOUND_DRIVER_GLOBALS->is_initialized;
	s_decibels gain = properties->gain.value > g_sound_silence_db.value ?
		properties->gain :
		(s_decibels const &)g_sound_driver_channel_silence;
	s_decibels new_gain = gain;
	bool source_mixed = properties->source_mixed;
	long channel_type = channel->channel_type;
	real reference_level_db = 0.0f;
	s_mixbin_settings mixbins;
	s_mixbin_settings discarded_mixbins;
	DSVOICEPROPS buffer_properties;
	DSVOICEPROPS submix_properties;

	// Extra voices take gain through a mix bin, with one entry for each channel of a stereo stream. The stream itself
	// then stays at full volume. Other voices use stream volume.
	if (force_update || !(decibels_change(new_gain.value, channel->gain.value) < k_level_change_db))
	{
		if (properties->output_voice_index >= SOUND_DRIVER_GLOBALS->standard_voice_count)
		{
			DSVOICEPROPS voice_properties;
			s_mixbin_settings mixbins;
			s_sound_driver_voice const *voice;

			channel->stream->GetVoiceProperties(&voice_properties);
			voice = &SOUND_DRIVER_GLOBALS->voices[properties->output_voice_index];
			sound_mixbins_initialize(&mixbins);
			switch (channel_type)
			{
			case _sound_channel_type_mono:
				sound_mixbins_add(&mixbins, voice->input_mixbin, gain);
				break;
			case _sound_channel_type_stereo:
				sound_mixbins_add(&mixbins, voice->input_mixbin, gain);
				sound_mixbins_add(&mixbins, voice->input_mixbin, gain);
				break;
			}
			mixbins.set_on_stream((s_mixbin_list *)&voice_properties, channel->stream);
			channel->stream->SetVolume(sound_decibels_to_volume(s_decibels(0ul)));
		}
		else
		{
			channel->stream->SetVolume(sound_decibels_to_volume(gain));
		}
		channel->gain = gain;
	}

	// The sends are rebuilt if a tested level differs from its last value by at least 0.1 dB. The left and right
	// gains are compared with 0 dB instead. For a sound without source mixing, either gain at least 0.1 dB
	// from zero triggers a rebuild every time.
	// A source-mixed sound has a mix bin or speakers of its own. Only its voice gain is tested, and only if it has
	// an output voice. The speaker gains are never tested, and sending them leaves the saved levels as they were.
	if (force_update || source_mixed != TEST_FIELD_BIT(channel->source_mixed) ||
		(!source_mixed && !((decibels_distance(channel->nonspatial_gain.value, properties->nonspatial_gain.value) < k_level_change_db) &&
			(decibels_distance(channel->level_offset.value, properties->level_offset.value) < k_level_change_db) &&
			(decibels_change(properties->left_gain.value, reference_level_db) < k_level_change_db) &&
			(decibels_change(properties->right_gain.value, reference_level_db) < k_level_change_db))) ||
		(properties->output_voice_index != NONE && !(decibels_distance(channel->voice_gain.value, properties->voice_gain.value) < k_level_change_db)))
	{
		/* The sends keep the flag for equal front levels in another bit than routing_flags does. */
		s_sound_send_parameters parameters;

		parameters.flags = 0;
		bit_vector_set(&parameters.flags, _sound_send_equal_front_levels_bit,
			field_bit_test(properties->routing_flags, _channel_equal_front_levels_bit));
		bit_vector_set(&parameters.flags, _sound_send_direct_speaker_bins_bit,
			field_bit_test(properties->routing_flags, _channel_direct_speaker_bins_bit));
		bit_vector_set(&parameters.flags, _sound_send_split_bit,
			field_bit_test(properties->routing_flags, _channel_split_sends_bit));
		bit_vector_set(&parameters.flags, _sound_send_unity_gain_bit,
			field_bit_test(properties->routing_flags, _channel_unity_send_gain_bit));

		byte channel_flags = channel->flags;

		if (source_mixed)
			channel_flags |= _channel_is_source_mixed_flag;
		else
			channel_flags &= ~_channel_is_source_mixed_flag;
		channel->flags = channel_flags;

		// Sum the four speaker powers and convert the result to dB for reverb. Overall gain stays separate.
		if (field_bit_test(properties->routing_flags, _channel_speaker_gains_bit))
		{
			memcpy(parameters.speaker_gains, properties->speaker_gains, sizeof(parameters.speaker_gains));

			real power = 0.0f;
			for (long i = 0; i < (long)NUMBEROF(parameters.speaker_gains); i++)
			{
				real speaker_gain = decibels_to_gain(parameters.speaker_gains[i]);

				power += speaker_gain * speaker_gain;
			}
			parameters.level = gain_to_decibels((real)sqrt(power));
			parameters.level_offset = properties->level_offset;
			parameters.flags |= 1 << _sound_send_speaker_gains_bit;
		}
		else
		{
			bool mixed = properties->source_mixed;	/* the same flag as source_mixed, read again as in the original */

			if (!mixed)
			{
				parameters.level = properties->nonspatial_gain;
				parameters.level_offset = properties->level_offset;
				parameters.left_send_gain = properties->left_gain;
				parameters.right_send_gain = properties->right_gain;
				parameters.flags |= 1 << _sound_send_effects_bit;
				channel->nonspatial_gain = properties->nonspatial_gain;
				channel->level_offset = properties->level_offset;
			}
			if (properties->output_voice_index != NONE)
			{
				parameters.voice_gain = properties->voice_gain;
				parameters.flags |= 1 << _sound_send_voice_bit;
				channel->voice_gain = properties->voice_gain;
			}
		}

		/* Extra voices normally take their levels on their own buffers. Separate speaker gains
		   always go through the stream, even for an extra voice. */
		if (properties->output_voice_index >= SOUND_DRIVER_GLOBALS->standard_voice_count &&
			!field_bit_test(parameters.flags, _sound_send_speaker_gains_bit))
		{
			DWORD status;

			sound_mixbins_initialize(&discarded_mixbins); /* set up but never used, as in the original */
			s_sound_driver_voice *voice = &SOUND_DRIVER_GLOBALS->voices[properties->output_voice_index];
			// The device is queried for both buffers even though only the submix result is used.
			voice->buffer->GetVoiceProperties(&buffer_properties);
			voice->submix->GetVoiceProperties(&submix_properties);
			if (field_bit_test(parameters.flags, _sound_send_voice_bit))
			{
				long volume = sound_decibels_to_volume(parameters.voice_gain);

				voice->buffer->SetVolume(volume);
			}
			else
				voice->buffer->SetVolume(k_minimum_volume);
			if (field_bit_test(parameters.flags, _sound_send_effects_bit))
			{
				c_channel_effects_view *effects_view = CHANNEL_EFFECTS();
				long submix_channel_type = SOUND_DRIVER_GLOBALS->surround;

				sound_mixbins_initialize(&mixbins);
				// For this submix, surround selects stereo or mono sends. Rear sends stay off.
				effects_view->add_effect_sends(&parameters, false, submix_channel_type, &mixbins);
				mixbins.set_on_buffer((s_mixbin_list *)&submix_properties, voice->submix);
				voice->submix->GetStatus(&status);
				if (!(status & DSBSTATUS_PLAYING))
					voice->submix->Play(0, 0, 0);
			}
			else
			{
				voice->submix->GetStatus(&status);
				if (status & DSBSTATUS_PLAYING)
					voice->submix->StopEx(0, 0);
			}
		}
		else
		{
			// Collect all active sends before replacing the stream's routing.
			sound_mixbins_initialize(&mixbins);
			if (field_bit_test(parameters.flags, _sound_send_effects_bit))
				CHANNEL_EFFECTS()->add_effect_sends(&parameters, SOUND_DRIVER_GLOBALS->surround, channel_type, &mixbins);
			if (field_bit_test(parameters.flags, _sound_send_voice_bit))
				CHANNEL_EFFECTS()->add_send(_mixbin_positional, channel_type, parameters.voice_gain, &mixbins);
			if (field_bit_test(parameters.flags, _sound_send_speaker_gains_bit))
				CHANNEL_EFFECTS()->add_sends(&parameters, SOUND_DRIVER_GLOBALS->surround, channel_type, &mixbins);
			CHANNEL_EFFECTS()->add_source_mixbins(properties, SOUND_DRIVER_GLOBALS->surround, channel_type, &mixbins);
			mixbins.set_on_stream(NULL, channel->stream);
		}
	}

	// Convert cents to device steps and add the base pitch for the sample rate. The cents are relative to the
	// recording, the steps to 48000 Hz.
	if (!keep_pitch)
	{
		long base_pitch;
		real device_pitch_steps;
		long pitch;

		switch (properties->sample_rate_index)
		{
		case _sound_sample_rate_22050:
			base_pitch = -k_sound_22050_pitch;
			break;
		case _sound_sample_rate_44100:
			base_pitch = -k_sound_44100_pitch;
			break;
		case _sound_sample_rate_32000:
			base_pitch = -k_sound_32000_pitch;
			break;
		default:
			__assume(0); /* there are only three sample rates */
			break;
		}
		device_pitch_steps = properties->pitch * k_device_pitch_steps_per_cent + (real)base_pitch;
		pitch = (long)PIN(device_pitch_steps, k_minimum_pitch_steps, k_maximum_pitch_steps);
		if (force_update || (real)abs(pitch - channel->pitch) >= k_pitch_change_steps)
		{
			channel->stream->SetPitch(pitch);
			channel->pitch = pitch;
		}
	}

	// Filter and effect changes can arrive even when pitch and gain stay fixed. The driver reads
	// s_looping_effect_playback as s_sound_channel_parameters.
	sound_driver_apply_channel_effects(channel_index, (s_sound_channel_parameters const *)effects, false);
}

// Prepares a channel for a new sound: gives it the output voice, a release of 0.1 seconds, the effects, and then the
// first gain, routing and pitch. NULL effects keep the old settings.
// A sound with a controller starts paused so the controller's sounds can start together.
// @retail 0x21f8a0
void sound_driver_channel_prepare(long channel_index, s_driver_channel_properties const *properties,
	s_looping_effect_playback const *effects)
{
	s_sound_channel *channel = (s_sound_channel *)&SOUND_DRIVER_GLOBALS->channels[channel_index];

	channel->flags |= _channel_prepared_flag;
	channel->controller_index = properties->controller_index;
	channel->offset = 0;
	if (channel->controller_index != NONE)
		channel->stream->Pause(DSSTREAMPAUSE_PAUSE);
	else
		channel->stream->Pause(DSSTREAMPAUSE_RESUME);
	sound_stream_set_envelope((s_sound_stream *)channel, 0.0f, k_channel_envelope_seconds);
	if (properties->output_voice_index != NONE)
	{
		channel->stream->SetOutputBuffer(SOUND_DRIVER_GLOBALS->voices[properties->output_voice_index].buffer);
		channel->voice_index = (byte)properties->output_voice_index;
	}
	else
	{
		channel->stream->SetOutputBuffer(NULL);
		channel->voice_index = k_sound_driver_no_voice;
	}
	sound_driver_apply_channel_effects(channel_index, (s_sound_channel_parameters const *)effects, true);

	// Send the initial gain, routing and pitch regardless of the previous settings. The effects are NULL because they
	// were sent above.
	channel->flags &= ~_channel_initialized_flag;
	sound_driver_channel_update(channel_index, properties, NULL, false);
	channel->flags |= _channel_initialized_flag;
}
