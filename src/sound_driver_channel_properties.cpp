// @flags /O2 /arch:SSE /Gr
/* Sets up a channel of the sound driver for a sound, and passes the sound's gain, routing and pitch on to the
   sound device while it plays. */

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

struct s_looping_effect_playback;
struct s_sound_channel_parameters;
struct s_mixbin_list;

/* What the game asks of a channel in each update (sound_voice_build_channel_properties). pitch is in cents. */
struct s_looping_channel_properties
{
	dword unknown00;
	long format;	/* e_sound_sample_rate */
	real pitch;
	s_decibels gain;
	short sound_class;
	short mixbin;
	s_decibels level_offset;
	s_decibels level;
	s_decibels left_gain;
	s_decibels right_gain;
	short voice_index;
	byte unknown26[2];
	s_decibels voice_gain;
	long controller_index;
	union
	{
		dword flags;	/* e_channel_property_flag */
		struct
		{
			dword source_mixed : 1;
			dword unknown_1 : 6;
			dword unknown_7 : 25;
		};
	};
	short speaker_mode;	/* e_sound_speaker_mode in sound_stream_codecs.cpp */
	byte unknown36[2];
	s_decibels speaker_gains[4];
};

enum
{
	/* the flags in s_sound_channel, which are set through their byte to match the original's code */
	k_channel_flags_offset = 3,
	_channel_initialized_flag = 0x1,
	_channel_prepared_flag = 0x10,	/* nothing reads it */
	_channel_is_source_mixed_flag = 0x20
};

/* a channel's stream (s_sound_stream), with the pitch and levels that it was last given */
struct s_sound_channel
{
	byte voice_index;
	char state : 3;
	char channel_count : 3;
	char unknown01_6 : 2;
	byte unknown02;
	byte initialized : 1;
	byte unknown03_1 : 4;
	byte source_mixed : 1;
	byte unknown03_6 : 2;
	byte unknown04[4];
	long pitch;
	s_decibels gain;
	s_decibels level;
	s_decibels voice_gain;
	s_decibels level_offset;
	s_sound_chunk *chunks[2];
	IDirectSoundStream *stream;
	long controller_index;
	long offset;
	c_sound_stream_codec *codec;
};

/* the levels from which the effect sends make a list of mix bins */
struct s_sound_send_parameters
{
	dword flags;	/* e_sound_send_bit */
	s_decibels level;
	s_decibels level_offset;
	s_decibels left_gain;
	s_decibels right_gain;
	s_decibels voice_gain;
	s_decibels speaker_gains[4];
};

/* the effect sends (c_sound_effects in sound_stream_codecs.cpp), with the methods that a channel uses */
class c_channel_effects_view
{
public:
	virtual void initialize(void *settings, void *buffers, bool rear) = 0;
	virtual void dispose() = 0;
	virtual void set_i3dl2(void *parameters, long unused) = 0;
	virtual void add_effect_sends(s_sound_send_parameters *parameters, bool rear, long mode, s_mixbin_settings *mixbins) = 0;
	virtual void add_send(long mixbin, long mode, s_decibels gain, s_mixbin_settings *mixbins) = 0;
	virtual void add_source_mixbins(s_looping_channel_properties const *source, bool rear, long mode, s_mixbin_settings *mixbins) = 0;
	virtual void add_sends(s_sound_send_parameters *parameters, bool rear, long mode, s_mixbin_settings *mixbins) = 0;
};

/* Silence for a gain below the floor; a second constant beside g_sound_silence_db, to match the original's code. */
extern s_decibel_constant const g_sound_driver_channel_silence = { k_sound_silence_db };

#define PIN(n, floor, ceiling) ((n) < (floor) ? (floor) : ((n) > (ceiling) ? (ceiling) : (n)))
#define CHANNEL_EFFECTS() ((c_channel_effects_view *)SOUND_DRIVER_GLOBALS->effects)

/* how far apart two levels are */
PRIVATE inline real decibels_distance(real first, real second)
{
	return (real)fabs(second - first);
}

/* the same, with the difference stored in a variable first, to match the original's code */
PRIVATE inline real decibels_change(real first, real second)
{
	real difference = first - second;

	return (real)fabs(difference);
}

/* a gain held between silence (-64 decibels) and full (0) */
PRIVATE inline s_decibels decibels_pin(s_decibels decibels)
{
	if (decibels.value < k_sound_silence_db)
		decibels = s_decibels(k_sound_silence_dword);
	else if (decibels.value > 0.0f)
		decibels = s_decibels(0ul);
	return decibels;
}

/* a gain in decibels to a linear gain (sound_decibels_to_gain) */
PRIVATE inline real decibels_to_gain(s_decibels decibels)
{
	s_decibels pinned = decibels_pin(decibels);
	real scaled = pinned.value * 0.05f;

	return (real)exp(scaled * 2.3025851f);
}

/* a linear gain to decibels (sound_gain_to_decibels) */
PRIVATE inline s_decibels gain_to_decibels(real gain)
{
	real clamped = gain < 0.0f ? 0.0f : (gain > 1.0f ? 1.0f : gain);
	real value;
	real decibels;

	if (gain > 0.0f && (value = (real)(20.0f * log10(clamped)), !(value < k_sound_silence_db)))
		decibels = value > 0.0f ? 0.0f : value;
	else
		decibels = k_sound_silence_db;
	return decibels_pin(decibels);
}

/* Updates stream gain, routing and pitch. Extra voices take gain through their input mix bin.
   Unless initialization forces an update, gain changes need at least 0.1 dB and pitch changes at least
   1.5 device steps. The keep_pitch flag skips pitch updates even during initialization. */
// @retail 0x21fa80
void sound_driver_channel_update(long channel_index, s_looping_channel_properties const *properties,
	s_looping_effect_playback const *effects, bool keep_pitch)
{
	s_sound_channel *channel = (s_sound_channel *)&SOUND_DRIVER_GLOBALS->channels[channel_index];
	bool force = !channel->initialized || !SOUND_DRIVER_GLOBALS->is_initialized;
	s_decibels gain = properties->gain.value > g_sound_silence_db.value ?
		properties->gain : (s_decibels const &)g_sound_driver_channel_silence;
	s_decibels new_gain = gain;
	bool source_mixed = properties->source_mixed;
	long mode = channel->channel_count;
	real zero = 0.0f;
	s_mixbin_settings mixbins;
	s_mixbin_settings unused_mixbins;
	DSVOICEPROPS buffer_properties;
	DSVOICEPROPS submix_properties;

	/* the gain: through the mix bin of an extra voice, or as the volume of the stream */
	if (force || !(decibels_change(new_gain.value, channel->gain.value) < 0.1f))
	{
		if (properties->voice_index >= SOUND_DRIVER_GLOBALS->standard_voice_count)
		{
			DSVOICEPROPS voice_properties;
			s_mixbin_settings mixbins;
			s_sound_driver_voice const *voice;

			channel->stream->GetVoiceProperties(&voice_properties);
			voice = &SOUND_DRIVER_GLOBALS->voices[properties->voice_index];
			sound_mixbins_initialize(&mixbins);
			switch (mode)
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

	/* The levels and the mix bins. A change in source mixing also rebuilds the sends. The left and right gains are compared
	   with zero because the channel keeps no previous values for them. */
	if (force || source_mixed != TEST_FIELD_BIT(channel->source_mixed) ||
		(!source_mixed && !((decibels_distance(channel->level.value, properties->level.value) < 0.1f) &&
			(decibels_distance(channel->level_offset.value, properties->level_offset.value) < 0.1f) &&
			(decibels_change(properties->left_gain.value, zero) < 0.1f) &&
			(decibels_change(properties->right_gain.value, zero) < 0.1f))) ||
		(properties->voice_index != NONE && !(decibels_distance(channel->voice_gain.value, properties->voice_gain.value) < 0.1f)))
	{
		/* The effect sends use different bit positions for the channel's routing flags. */
		s_sound_send_parameters parameters;

		parameters.flags = 0;
		bit_vector_set(&parameters.flags, _sound_send_equal_front_levels_bit,
			field_bit_test(properties->flags, _channel_equal_front_levels_bit));
		bit_vector_set(&parameters.flags, _sound_send_direct_speaker_bins_bit,
			field_bit_test(properties->flags, _channel_direct_speaker_bins_bit));
		bit_vector_set(&parameters.flags, _sound_send_split_bit,
			field_bit_test(properties->flags, _channel_split_sends_bit));
		bit_vector_set(&parameters.flags, _sound_send_unity_gain_bit,
			field_bit_test(properties->flags, _channel_unity_send_gain_bit));

		byte channel_flags = ((byte *)channel)[k_channel_flags_offset];

		if (source_mixed)
			channel_flags |= _channel_is_source_mixed_flag;
		else
			channel_flags &= ~_channel_is_source_mixed_flag;
		((byte *)channel)[k_channel_flags_offset] = channel_flags;

		/* With separate speaker gains, the overall level comes from the sum of their linear powers. */
		if (field_bit_test(properties->flags, _channel_speaker_gains_bit))
		{
			memcpy(parameters.speaker_gains, properties->speaker_gains, sizeof(parameters.speaker_gains));

			real power = 0.0f;
			for (long i = 0; i < 4; i++)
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
			bool mixed = properties->source_mixed;

			if (!mixed)
			{
				parameters.level = properties->level;
				parameters.level_offset = properties->level_offset;
				parameters.left_gain = properties->left_gain;
				parameters.right_gain = properties->right_gain;
				parameters.flags |= 1 << _sound_send_effects_bit;
				channel->level = properties->level;
				channel->level_offset = properties->level_offset;
			}
			if (properties->voice_index != NONE)
			{
				parameters.voice_gain = properties->voice_gain;
				parameters.flags |= 1 << _sound_send_voice_bit;
				channel->voice_gain = properties->voice_gain;
			}
		}

		/* Extra voices normally take their levels on their own buffers. Separate speaker gains
		   always go through the stream, even for an extra voice. */
		if (properties->voice_index >= SOUND_DRIVER_GLOBALS->standard_voice_count &&
			!field_bit_test(parameters.flags, _sound_send_speaker_gains_bit))
		{
			DWORD status;

			sound_mixbins_initialize(&unused_mixbins); /* set up but never used, as in the original */
			s_sound_driver_voice *voice = &SOUND_DRIVER_GLOBALS->voices[properties->voice_index];
			voice->buffer->GetVoiceProperties(&buffer_properties);
			voice->submix->GetVoiceProperties(&submix_properties);
			if (field_bit_test(parameters.flags, _sound_send_voice_bit))
			{
				long volume = sound_decibels_to_volume(parameters.voice_gain);

				voice->buffer->SetVolume(volume);
			}
			else
				voice->buffer->SetVolume(-10000);	/* hundredths of a decibel */
			if (field_bit_test(parameters.flags, _sound_send_effects_bit))
			{
				c_channel_effects_view *effects_view = CHANNEL_EFFECTS();
				long surround = SOUND_DRIVER_GLOBALS->surround;

				sound_mixbins_initialize(&mixbins);
				// For this submix, surround selects stereo or mono sends. Rear sends stay off.
				effects_view->add_effect_sends(&parameters, false, surround, &mixbins);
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
			sound_mixbins_initialize(&mixbins);
			if (field_bit_test(parameters.flags, _sound_send_effects_bit))
				CHANNEL_EFFECTS()->add_effect_sends(&parameters, SOUND_DRIVER_GLOBALS->surround, mode, &mixbins);
			if (field_bit_test(parameters.flags, _sound_send_voice_bit))
				CHANNEL_EFFECTS()->add_send(_mixbin_positional, mode, parameters.voice_gain, &mixbins);
			if (field_bit_test(parameters.flags, _sound_send_speaker_gains_bit))
				CHANNEL_EFFECTS()->add_sends(&parameters, SOUND_DRIVER_GLOBALS->surround, mode, &mixbins);
			CHANNEL_EFFECTS()->add_source_mixbins(properties, SOUND_DRIVER_GLOBALS->surround, mode, &mixbins);
			mixbins.set_on_stream(NULL, channel->stream);
		}
	}

	if (!keep_pitch)
	{
		/* from device_pitch_steps to the pitch of the sound device, with that of the sound's own sample rate as the base */
		long base;
		real device_pitch_steps;
		long pitch;

		switch (properties->format)
		{
		case _sound_sample_rate_22050:
			base = -k_sound_22050_pitch;
			break;
		case _sound_sample_rate_44100:
			base = -k_sound_44100_pitch;
			break;
		case _sound_sample_rate_32000:
			base = -k_sound_32000_pitch;
			break;
		default:
			__assume(0); /* there are only three sample rates */
			break;
		}
		device_pitch_steps = properties->pitch * k_device_pitch_steps_per_cent + (real)base;
		pitch = (long)PIN(device_pitch_steps, -32767.0f, 8191.0f);
		if (force || (real)abs(pitch - channel->pitch) >= 1.5f)
		{
			channel->stream->SetPitch(pitch);
			channel->pitch = pitch;
		}
	}
	sound_driver_apply_channel_effects(channel_index, (s_sound_channel_parameters const *)effects, false);
}

// Gets a channel ready for a new sound: its envelope (a release of 0.1 seconds), its voice and all its
// settings. A sound with a controller starts out paused, so that sound_driver_synchronize_controller_streams
// can start it together with the others of that controller.
// @retail 0x21f8a0
void sound_driver_channel_prepare(long channel_index, s_looping_channel_properties const *properties,
	s_looping_effect_playback const *effects)
{
	s_sound_channel *channel = (s_sound_channel *)&SOUND_DRIVER_GLOBALS->channels[channel_index];

	*((byte *)channel + k_channel_flags_offset) |= _channel_prepared_flag;
	channel->controller_index = properties->controller_index;
	channel->offset = 0;
	if (channel->controller_index != NONE)
		channel->stream->Pause(1);
	else
		channel->stream->Pause(0);
	sound_stream_set_envelope((s_sound_stream *)channel, 0.0f, 0.1f);
	if (properties->voice_index != NONE)
	{
		channel->stream->SetOutputBuffer(SOUND_DRIVER_GLOBALS->voices[properties->voice_index].buffer);
		channel->voice_index = (byte)properties->voice_index;
	}
	else
	{
		channel->stream->SetOutputBuffer(NULL);
		channel->voice_index = 0xff;	/* NONE */
	}
	sound_driver_apply_channel_effects(channel_index, (s_sound_channel_parameters const *)effects, true);
	/* The first update of a sound sends everything. */
	*((byte *)channel + k_channel_flags_offset) &= ~_channel_initialized_flag;
	sound_driver_channel_update(channel_index, properties, NULL, false);
	*((byte *)channel + k_channel_flags_offset) |= _channel_initialized_flag;
}
