// @flags /O2 /arch:SSE /Gr
/* The channels of the sound driver, each a stream that plays chunks of sound data, and what the driver
   does once a frame: the filters and effects of the channels, the listener and the reverbs around it. Also
   the impulse buffers, which play short curves into a mix bin. */

#include "base_definitions.h"
#include <xtl.h>
#include <math.h>
#include "real_math_types.h"
#include <stddef.h>
#include <string.h>
#include "sound_driver.h"
#include "sound_stream_codecs.h"
#include "sound_mixbins.h"
#include "slot_handler.h"
#include "sound_driver_channels.h"
#include "tag_function.h"
#include "xmemalloc_overrides.h"
#include "sound_gain_curves.h"
#include "biped_airborne.h"
#include "sound_random_parameters.h"
#include "sound_effects_image.h"
#include "sound_permutation_timing.h"
#include "layout_checks.h"

CHECK_SIZE(s_sound_driver_globals, 0x2ad8);
CHECK_OFFSET(s_sound_driver_globals, direct_sound, 0x2ab0);
CHECK_OFFSET(s_sound_driver_globals, reverbs, 0x2950);

/* the two codecs of the streams (sound_stream_codecs.cpp), used here as c_sound_stream_codec */
class c_wma_codec;

/* Which channels are in which state (e_sound_stream_state), a bit for each, and which of the standard voices
   are free. The first and last channels are those of each stream type (e_sound_channel_type). */
struct s_sound_driver_channel_usage
{
	dword channels_by_state[k_sound_stream_state_count][4];
	long first_channel[k_sound_channel_type_count];
	long last_channel[k_sound_channel_type_count];
	dword free_voices[2];
};

/* an impulse: which of the two buffers plays it, its curve, and an identifier of the curve by which the
   driver knows whether the buffer already holds it */
struct s_sound_impulse_view
{
	short index;
	short mixbin;
	byte unknown04[4];
	s_tag_data const *function;
	long identifier;
};

struct s_looping_impulse_parameters;

enum
{
	k_silent_volume = -6400,	/* -64 decibels */
	k_stream_playing_status_bit = 16,
	/* the two low-frequency oscillators of a channel: one for its filter and amplitude, one for its pitch */
	k_combined_oscillator = 0,
	k_pitch_oscillator = 1
};
#define k_lfo_delay_steps_per_second 1500.0f
#define k_lfo_steps_per_hertz 43.69066619873047f

void __stdcall sound_driver_stream_callback(LPVOID stream_context, LPVOID completed_chunk, DWORD status);

#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define PIN(n, floor, ceiling) ((n) < (floor) ? (floor) : ((n) > (ceiling) ? (ceiling) : (n)))

static inline s_sound_stream *sound_driver_channel_get(long channel_index)
{
	return &SOUND_DRIVER_GLOBALS->channels[channel_index];
}

/* stops a channel's stream at once and gives up its chunks */
static inline void sound_driver_channel_flush(s_sound_stream *stream)
{
	stream->stream->Flush();
	stream->codec->stop();
	stream->state = _sound_stream_stopped;
	sound_stream_release_chunks(stream);
	stream->flushing = 0;
}

/* The flushing flag keeps the callback from submitting more data while the channel stops.
   Keep the status read even though the result is unused. */
static inline void sound_driver_channel_halt(s_sound_stream *stream)
{
	DWORD status;

	stream->flushing = 1;
	stream->stream->GetStatus(&status);
	sound_driver_channel_flush(stream);
}

// Encodes equalizer boosts from 0 to 0x7fff and cuts from 0xc000 to 0xdfff.
// A cut small enough to truncate to zero gives the same coefficient as zero decibels.
// @retail 0x21e330
long sound_filter_eq_gain_coefficient(real decibels)
{
	long value = real_truncate((real)((exp(decibels * 0.115129255f) - 1.0f) * 8192.0f));
	if (value >= 0)
	{
		if (value > 0x7fff)
		{
			return 0x7fff;
		}
		return value;
	}
	else
	{
		long negative = 0xc000 - value;

		if (negative < 0xc000)
		{
			return 0xc000;
		}
		return negative > 0xdfff ? 0xdfff : negative;
	}
}

// Takes new effect sends into use in place of the old ones, or sets up the same ones again, with the current
// mix and room.
// @retail 0x21e3b0
void sound_driver_set_effects(c_sound_driver_effects *effects)
{
	s_sound_driver_globals *globals = SOUND_DRIVER_GLOBALS;

	if (globals->effects)
	{
		globals->effects->dispose();
		globals = SOUND_DRIVER_GLOBALS;
	}
	globals->effects = effects;
	effects->initialize(globals->effect_levels_a, globals->effect_mixbins, globals->surround);
	SOUND_DRIVER_GLOBALS->effects->set_i3dl2(&g_sound_driver_effect_parameters.direct, SOUND_DRIVER_GLOBALS->surround);
}

// Fills in the wave format and the codec of a stream type (e_sound_channel_type). The packed data of mono and
// stereo sounds goes to the sound device as it is. WMA is stereo that the codec decodes first.
// @retail 0x21e410
void sound_driver_get_stream_format(long type, XBOXADPCMWAVEFORMAT *format, c_sound_stream_codec **codec)
{
	if (type != _sound_channel_type_wma)
	{
		WORD channels;

		format->wfx.wFormatTag = WAVE_FORMAT_XBOX_ADPCM;
		format->wfx.wBitsPerSample = 4;
		channels = (WORD)(type == _sound_channel_type_stereo ? 2.0f : 1.0f);
		format->wfx.nChannels = channels;
		format->wfx.nSamplesPerSec = 44100;
		format->wfx.cbSize = 2;
		format->wSamplesPerBlock = 64;
		format->wfx.nBlockAlign = channels * 36;
		format->wfx.nAvgBytesPerSec = format->wfx.nBlockAlign * 689;	/* 44100 / 64 */
		*codec = (c_sound_stream_codec *)&g_sound_stream_pcm_codec;
	}
	else
	{
		format->wfx.wFormatTag = WAVE_FORMAT_PCM;
		format->wfx.nChannels = 2;
		format->wfx.nSamplesPerSec = 44100;
		format->wfx.nAvgBytesPerSec = 44100 * 4;
		format->wfx.nBlockAlign = 4;
		format->wfx.wBitsPerSample = 16;
		format->wfx.cbSize = 0;
		*codec = (c_sound_stream_codec *)&g_sound_stream_wma_codec;
	}
}

// Creates the stream of a channel, which can hold two packets at a time.
// @retail 0x21f4e0
bool sound_driver_create_channel(long channel_index, long type)
{
	s_sound_stream *stream = sound_driver_channel_get(channel_index);
	c_sound_stream_codec *codec = NULL;
	DSSTREAMDESC description;
	XBOXADPCMWAVEFORMAT format;

	memset(&description, 0, sizeof(description));
	sound_driver_get_stream_format(type, &format, &codec);
	description.lpwfxFormat = (LPWAVEFORMATEX)&format;
	description.dwFlags = 0;
	description.dwMaxAttachedPackets = 2;
	description.lpfnCallback = sound_driver_stream_callback;
	description.lpvContext = (LPVOID)channel_index;
	return sound_stream_create(stream, codec, &description, (short)type);
}

// The device returns the completed chunk to the codec even on failure. Only a successful packet
// prompts another update, and only if the stream is neither flushing nor marked as on its last chunk.
// @retail 0x220730
void __stdcall sound_driver_stream_callback(LPVOID stream_context, LPVOID completed_chunk, DWORD status)
{
	if (completed_chunk)
	{
		long channel_index = (long)stream_context;

		if (PIN(channel_index, 0, SOUND_DRIVER_GLOBALS->channel_count - 1) == channel_index)
		{
			s_sound_stream *stream = sound_driver_channel_get(channel_index);

			stream->codec->chunk_finished(stream, (s_sound_chunk *)completed_chunk, status);
			if (status == XMEDIAPACKET_STATUS_SUCCESS && !(stream->flushing || stream->is_last_chunk))
			{
				sound_stream_update(stream);
			}
		}
	}
}

// @retail 0x21f570
void sound_driver_pause_impulses(void)
{
	long i;

	for (i = 0; i < k_sound_driver_impulse_count; i++)
	{
		IDirectSoundBuffer_Pause(SOUND_DRIVER_GLOBALS->impulse_buffers[i], DSBPAUSE_PAUSE);
	}
}

// @retail 0x21f5a0
void sound_driver_resume_impulses(void)
{
	long i;

	for (i = 0; i < k_sound_driver_impulse_count; i++)
	{
		IDirectSoundBuffer_Pause(SOUND_DRIVER_GLOBALS->impulse_buffers[i], DSBPAUSE_RESUME);
	}
}

// Sets the headroom, from 0 to 7, of one of the 32 mix bins. The scripts use it.
// @retail 0x21f490
void sound_driver_set_mixbin_headroom(long mixbin, long headroom)
{
	if (PIN(mixbin, 0, k_mixbin_count - 1) == mixbin)
	{
		IDirectSound_SetMixBinHeadroom(SOUND_DRIVER_GLOBALS->direct_sound, mixbin, PIN(headroom, 0, 7));
	}
}

// Starts the active streams of one controller at the same moment.
// @retail 0x21f430
void __stdcall sound_driver_synchronize_controller_streams(long controller_index)
{
	s_sound_driver_globals *globals = SOUND_DRIVER_GLOBALS;
	bool paused = false;
	long i;

	for (i = 0; i < globals->channel_count; i++)
	{
		if (globals->channels[i].controller_index == controller_index && globals->channels[i].state)
		{
			IDirectSoundStream_Pause(globals->channels[i].stream, DSSTREAMPAUSE_SYNCHPLAYBACK);
			globals = SOUND_DRIVER_GLOBALS;
			paused = true;
		}
	}
	if (paused)
	{
		IDirectSound_SynchPlayback(globals->direct_sound);
	}
}

/* the factor for a change in pitch, in steps of the sound device (k_device_pitch_steps_per_octave) */
static inline real sound_pitch_ratio(long steps)
{
	real octaves = steps / 4096.0f;

	return (real)exp(octaves * 0.693147182f);	/* the natural logarithm of 2 */
}

// Returns how fast a channel plays its sound, 1 being the normal speed. The constants take away what
// sound_driver_channel_update adds to the pitch for the sample rate of the sound.
// @retail 0x21f650
real sound_driver_channel_playback_rate(long channel_index, long sample_rate_index)
{
	s_sound_stream *stream = sound_driver_channel_get(channel_index);
	real result;

	switch (sample_rate_index)
	{
	case _sound_sample_rate_22050:
		result = sound_pitch_ratio(stream->pitch + k_sound_22050_pitch);
		break;
	case _sound_sample_rate_44100:
		result = sound_pitch_ratio(stream->pitch + k_sound_44100_pitch);
		break;
	default:
		result = sound_pitch_ratio(stream->pitch + k_sound_32000_pitch);
		break;
	}
	return result;
}

// Tells the game which channels and voices it can give to a sound.
// @retail 0x21f360
void __stdcall sound_driver_get_channel_usage(s_sound_driver_channel_usage *usage)
{
	s_sound_driver_globals *globals = SOUND_DRIVER_GLOBALS;
	long i;

	memset(usage, 0, sizeof(*usage));
	memset(usage->free_voices, 0xff, ((globals->standard_voice_count + 31) >> 5) * sizeof(dword));
	for (i = 0; i < globals->channel_count; i++)
	{
		s_sound_stream *stream = &globals->channels[i];
		dword *by_state = usage->channels_by_state[stream->state];

		by_state[i >> 5] |= 1 << (i & 31);
		if (stream->voice_index != 0xff && stream->state)
		{
			char voice_index = stream->voice_index;
			dword *free_voices = usage->free_voices;

			free_voices[voice_index >> 5] &= ~(1 << (voice_index & 31));
		}
	}
	i = 0;
	do
	{
		usage->first_channel[i] = globals->first_channel[i];
		usage->last_channel[i] = globals->last_channel[i];
		i++;
	}
	while (i < k_sound_channel_type_count);
}

// Stops the channel and saves a nonnegative byte offset for the next ADPCM chunk. WMA ignores it.
// A channel with a controller stays paused until sound_driver_synchronize_controller_streams starts it.
// @retail 0x21f5d0
void sound_driver_reset_channel(long channel_index, long offset)
{
	s_sound_stream *stream = sound_driver_channel_get(channel_index);

	sound_driver_channel_halt(stream);
	stream->gain = k_sound_silence_bits;
	sound_stream_stop(stream);
	stream->offset = offset > 0 ? offset : 0;
	if (stream->controller_index != NONE)
	{
		IDirectSoundStream_Pause(stream->stream, DSSTREAMPAUSE_PAUSE);
	}
	sound_stream_set_envelope(stream, 0.1f, 0.1f);
}

// @retail 0x21f290
void sound_driver_stop_all_channels(void)
{
	long i;

	for (i = 0; i < SOUND_DRIVER_GLOBALS->channel_count; i++)
	{
		s_sound_stream *stream = sound_driver_channel_get(i);

		sound_driver_channel_halt(stream);
		stream->gain = k_sound_silence_bits;
		sound_stream_stop(stream);
	}
}

// Takes over the levels and settings of a sound mix for the effect sends (sound_mix_apply).
// @retail 0x21f6d0
void __stdcall sound_driver_apply_mix(dword const *levels_a, dword const *levels_b, void const *settings)
{
	s_sound_driver_globals *globals = SOUND_DRIVER_GLOBALS;

	globals->effect_levels_a[0] = levels_a[0];
	globals->effect_levels_a[1] = levels_a[1];
	globals->effect_levels_b[0] = levels_b[0];
	globals->effect_levels_b[1] = levels_b[1];
	memcpy(globals->effect_settings, settings, sizeof(globals->effect_settings));
	sound_driver_set_effects(globals->effects);
}

// Restarts the looping buffer at full volume. A new identifier replaces its samples with values from the curve
// at 0.001 intervals from 0 through 0.999. The buffer feeds _mixbin_impulse whatever valid bin is asked for.
// @retail 0x21f720
void __stdcall sound_driver_trigger_impulse(s_looping_impulse_parameters const *parameters_)
{
	s_sound_impulse_view const *parameters = (s_sound_impulse_view const *)parameters_;

	if (PIN(parameters->mixbin, 0, k_mixbin_count - 1) == parameters->mixbin &&
		PIN(parameters->index, 0, k_sound_driver_impulse_count - 1) == parameters->index)
	{
		long index = parameters->index;
		LPDIRECTSOUNDBUFFER buffer = SOUND_DRIVER_GLOBALS->impulse_buffers[index];

		if (parameters->identifier != SOUND_DRIVER_GLOBALS->impulse_ids[index])
		{
			byte *data;
			DWORD size;
			dword i;

			IDirectSoundBuffer_Pause(buffer, DSBPAUSE_PAUSE);
			IDirectSoundBuffer_Lock(buffer, 0, k_sound_driver_impulse_buffer_size, (LPVOID *)&data, &size, NULL, NULL, 0);
			for (i = 0; i < size; i++)
			{
				real value = tag_function_evaluate(parameters->function, (long)i * 0.001f, 0.0f);
				byte level = (byte)real_to_long(value * 255.0f);
				data[i] = level > 0xff ? 0xff : level;
			}
			IDirectSoundBuffer_Pause(buffer, DSBPAUSE_RESUME);
			SOUND_DRIVER_GLOBALS->impulse_ids[index] = parameters->identifier;
		}
		IDirectSoundBuffer_SetCurrentPosition(buffer, 0);
		IDirectSoundBuffer_SetVolume(buffer, 0);
	}
}

/* the WMA codec (sound_stream_codecs.cpp), with the one method used here */
class c_wma_codec
{
public:
	void release_decoder();
};

/* the effects image of the sound processor (network_voice.h) */
struct s_voice_effects
{
	LPDSEFFECTIMAGEDESC description;
	short indices[15];
	word changed;
	word previous_changed;
	byte unknown26[2];
	dword effects[4][2];
};

extern s_voice_effects *g_sound_effects_image;

// Shuts the driver down: releases its streams, its voices, the sound device and the WMA decoder.
// @retail 0x21eae0
void sound_driver_dispose(void)
{
	sound_driver_stop_all_channels();

	if (SOUND_DRIVER_GLOBALS->channels)
	{
		for (long i = 0; i < SOUND_DRIVER_GLOBALS->channel_count; i++)
		{
			IDirectSoundStream **stream = &SOUND_DRIVER_GLOBALS->channels[i].stream;

			if (*stream)
			{
				(*stream)->Release();
				*stream = NULL;
			}
		}
		SOUND_DRIVER_GLOBALS->channel_count = 0;
	}

	if (SOUND_DRIVER_GLOBALS->voices)
	{
		for (long i = 0; i < SOUND_DRIVER_GLOBALS->voice_count; i++)
		{
			s_sound_driver_voice *voice = &SOUND_DRIVER_GLOBALS->voices[i];

			if (voice->buffer)
			{
				IDirectSoundBuffer_Release(voice->buffer);
				voice->buffer = NULL;
			}
			if (voice->submix)
			{
				IDirectSoundBuffer_Release(voice->submix);
				voice->submix = NULL;
			}
		}
	}

	if (SOUND_DRIVER_GLOBALS->direct_sound)
	{
		IDirectSound_Release(SOUND_DRIVER_GLOBALS->direct_sound);
		SOUND_DRIVER_GLOBALS->direct_sound = NULL;
	}

	((c_wma_codec *)&g_sound_stream_wma_codec)->release_decoder();
	g_sound_driver_static_block = NULL;
	SOUND_DRIVER_GLOBALS->is_initialized = false;
}

/* A block of data for effects of the sound processor (s_effect_data_header). effect_mask has a bit for each
   effect that gets the data. The data goes to the given offset in the state of the effect; offset and size are
   in bytes. */
struct s_sound_effect_data
{
	dword effect_mask;
	byte flags;	/* e_sound_effect_data_flag */
	byte unknown05[3];
	word offset;
	word size;
	byte data[4];
};

/* iterates the set bits of a mask */
struct s_bit_iterator
{
	dword mask;
	long index;
};

static inline bool bit_iterator_next(s_bit_iterator *iterator)
{
	for (dword index = iterator->index + 1; index < 32; index++)
	{
		dword bit = 1 << index;

		if (iterator->mask < bit)
			break;
		if (iterator->mask & bit)
		{
			iterator->index = index;
			return true;
		}
	}
	return false;
}

#define EFFECT_DATA(i) ((s_sound_effect_data const *)&buffer[(i) + 1])

// The first word counts components. A component can supply four speaker blocks, so walk by size in
// bytes instead. Each block has a 12-byte header and its data rounds up to a whole dword.
// Enabled blocks mark their effects as used even if no data changes. Full descriptions always go
// through, while partial writes must fit and differ from the current state.
// @retail 0x21f960
void sound_driver_apply_effect_blocks(dword size, dword const *buffer)
{
	if (buffer && size)
	{
		struct { s_bit_iterator effect_bit_iterator; dword parameter_byte_count; dword parameter_offset; long payload_word_count; } scan;
		scan.payload_word_count = (size - 4) >> 2;

		for (long i = 0; i < scan.payload_word_count; i += (EFFECT_DATA(i)->size + 0xf) >> 2)
		{
			if (!(EFFECT_DATA(i)->flags & _sound_effect_data_skipped_flag))
			{

				scan.effect_bit_iterator.mask = EFFECT_DATA(i)->effect_mask;
				scan.effect_bit_iterator.index = NONE;
				while (bit_iterator_next(&scan.effect_bit_iterator))
				{
					long effect_index = scan.effect_bit_iterator.index;

					if (EFFECT_DATA(i)->flags & _sound_effect_data_whole_effect_flag)
					{
						XAudioSetEffectData(effect_index, (LPCDSFX_HIGH_LEVEL_EFFECT_DESCRIPTION)EFFECT_DATA(i)->data, NULL);
					}
					else
					{
						scan.parameter_byte_count = EFFECT_DATA(i)->size;
						scan.parameter_offset = EFFECT_DATA(i)->offset;
						if ((dword)(EFFECT_DATA(i)->offset + EFFECT_DATA(i)->size) <=
							g_sound_effects_image->description->aEffectMaps[effect_index].dwStateSize * 4 &&
							memcmp(EFFECT_DATA(i)->data,
								(byte *)g_sound_effects_image->description->aEffectMaps[effect_index].lpvStateSegment +
									scan.parameter_offset, scan.parameter_byte_count) != 0)
						{
							IDirectSound_SetEffectData(SOUND_DRIVER_GLOBALS->direct_sound, effect_index, scan.parameter_offset,
								EFFECT_DATA(i)->data, scan.parameter_byte_count, DSFX_IMMEDIATE);
						}
					}
				}
				g_sound_effects_image->changed |= (word)EFFECT_DATA(i)->effect_mask;
			}
		}
	}
}

struct s_sound_random_parameter
{
	real lower;
	real upper;
	real offset;
	real variation;
};

/* Each filter takes two frequency and gain pairs. In the combined mode the first pair is for the
   low-pass filter and the second for the equalizer. */
enum e_sound_filter_mode
{
	_sound_filter_equalizer,
	_sound_filter_low_pass,
	_sound_filter_both	/* only for mono channels */
};

/* a filter for a channel; what the coefficients are depends on the mode
   (sound_driver_apply_channel_effects) */
struct s_sound_filter_parameters
{
	long mode;	/* e_sound_filter_mode */
	long quality;
	s_sound_random_parameter coefficients[4];
};

/* A slow oscillation of a channel's sound. The values are its delay, its frequency and how much it changes
   the pitch, or, for the combined one, the filter cutoff and the amplitude. */
struct s_sound_lfo_parameters
{
	s_sound_random_parameter values[4];
};

/* The effects of a sound on its channel. filter, pitch_lfo and combined_lfo may be NULL. interpolation
   says where the parameters lie between their bounds, and seed gives their random parts. effect_data_size
   is the number of bytes in effect_words. */
struct s_sound_channel_parameters
{
	dword seed;
	real interpolation;
	byte unknown08[8];
	s_sound_filter_parameters const *filter;
	s_sound_lfo_parameters const *pitch_lfo;
	s_sound_lfo_parameters const *combined_lfo;
	dword effect_words[0x100];
	dword effect_data_size;
};

CHECK_OFFSET(s_sound_channel_parameters, effect_data_size, 0x41c);

// A new sound forces an update of the filter and both oscillators, clearing any it does not use. Later updates skip
// the filter if interpolation has barely changed. The effect blocks still go through. The volatile accesses are there
// to match the original's code.
// @retail 0x2201f0
void sound_driver_apply_channel_effects(long channel_index, s_sound_channel_parameters const *parameters, bool force)
{
	if (parameters)
	{
		s_sound_stream *stream = sound_driver_channel_get(channel_index);
		real interpolation = parameters->interpolation;
		dword seed;
		long channel_type;
		bool filter_set = false;
		bool pitch_set = false;
		bool combined_set = false;
		seed = parameters->seed;
		channel_type = stream->channel_count;
		/* the filter */
		s_sound_filter_parameters const *filter = parameters->filter;
		if (filter)
		{
			if (!force && fabs(parameters->interpolation - *(real *)stream->last_interpolation) < 0.0001f)
				goto finished;
			DSFILTERDESC description = {0};
			real a = sound_evaluate_random_parameter(&filter->coefficients[0], &seed, interpolation);
			real b = sound_evaluate_random_parameter(&filter->coefficients[1], &seed, interpolation);
			real c = sound_evaluate_random_parameter(&filter->coefficients[2], &seed, interpolation);
			real d = sound_evaluate_random_parameter(&filter->coefficients[3], &seed, interpolation);
			switch (filter->mode)
			{
			case _sound_filter_equalizer:
				*(volatile DWORD *)&description.dwMode = DSFILTER_MODE_PARAMEQ;
				{
					long quality = *(long volatile const *)&filter->quality;
					description.dwQCoefficient = PIN(quality, 0, 7);
				}
				description.adwCoefficients[0] = sound_filter_frequency_coefficient(a);
				description.adwCoefficients[1] = sound_filter_eq_gain_coefficient(b);
				description.adwCoefficients[2] = sound_filter_frequency_coefficient(c);
				description.adwCoefficients[3] = sound_filter_eq_gain_coefficient(d);
				break;
			case _sound_filter_low_pass:
				description.dwMode = DSFILTER_MODE_DLS2;
				description.adwCoefficients[0] = sound_filter_frequency_coefficient(a);
				description.adwCoefficients[1] = sound_filter_gain_coefficient(b);
				description.adwCoefficients[2] = sound_filter_frequency_coefficient(c);
				description.adwCoefficients[3] = sound_filter_gain_coefficient(d);
				break;
			case _sound_filter_both:
				if (channel_type != _sound_channel_type_mono)
					goto filter_finished;
				*(volatile DWORD *)&description.dwMode = DSFILTER_MODE_MULTI;
				{
					long quality = *(long volatile const *)&filter->quality;
					description.dwQCoefficient = PIN(quality, 0, 7);
				}
				description.adwCoefficients[0] = sound_filter_frequency_coefficient(a);
				description.adwCoefficients[1] = sound_filter_gain_coefficient(b);
				description.adwCoefficients[2] = sound_filter_frequency_coefficient(c);
				description.adwCoefficients[3] = sound_filter_eq_gain_coefficient(d);
				break;
			default:
				goto filter_finished;
			}
			filter_set = true;
			stream->stream->SetFilter(&description);
		}
	filter_finished:
		if (force)
		{
			/* the oscillation of the pitch */
			s_sound_lfo_parameters const *pitch = parameters->pitch_lfo;
			if (pitch)
			{
				DSLFODESC description = {0};
				description.dwLFO = k_pitch_oscillator;
				real delay = sound_evaluate_random_parameter(&pitch->values[0], &seed, interpolation);
				real frequency = sound_evaluate_random_parameter(&pitch->values[1], &seed, interpolation);
				real amount = sound_evaluate_random_parameter(&pitch->values[2], &seed, interpolation);
				long value = real_truncate(delay * k_lfo_delay_steps_per_second);
				description.dwDelay = PIN(value, 0, 0xffff);
				value = real_truncate(frequency * k_lfo_steps_per_hertz);
				description.dwDelta = PIN(value, 0, 0x3ff);
				value = real_truncate(amount * 128.0f);
				description.lPitchModulation = PIN(value, -128, 127);
				stream->stream->SetLFO(&description);
				pitch_set = true;
			}
			/* that of the filter cutoff and the amplitude */
			s_sound_lfo_parameters const *combined = parameters->combined_lfo;
			if (combined)
			{
				DSLFODESC description = {0};
				description.dwLFO = k_combined_oscillator;
				real delay = sound_evaluate_random_parameter(&combined->values[0], &seed, interpolation);
				real frequency = sound_evaluate_random_parameter(&combined->values[1], &seed, interpolation);
				real cutoff = sound_evaluate_random_parameter(&combined->values[2], &seed, interpolation);
				real amplitude = sound_evaluate_random_parameter(&combined->values[3], &seed, interpolation);
				long value = real_truncate(delay * k_lfo_delay_steps_per_second);
				description.dwDelay = PIN(value, 0, 0xffff);
				value = real_truncate(frequency * k_lfo_steps_per_hertz);
				description.dwDelta = PIN(value, 0, 0x3ff);
				value = real_truncate(cutoff * 16.0f);
				description.lFilterCutOffRange = PIN(value, -128, 127);
				value = real_truncate(amplitude * 16.0f);
				description.lAmplitudeModulation = PIN(value, -128, 128);
				stream->stream->SetLFO(&description);
				combined_set = true;
			}
			/* Clear what the sound before had and this one has not. */
			if (!filter_set)
			{
				DSFILTERDESC description;
				memset(&description.dwQCoefficient, 0, sizeof(description) - sizeof(description.dwMode));
				description.dwMode = DSFILTER_MODE_BYPASS;
				stream->stream->SetFilter(&description);
			}
			if (!pitch_set)
			{
				DSLFODESC description = {0};
				description.dwLFO = k_pitch_oscillator;
				stream->stream->SetLFO(&description);
			}
			if (!combined_set)
			{
				DSLFODESC description;
				memset(&description.dwDelay, 0, sizeof(description) - sizeof(description.dwLFO));
				description.dwLFO = k_combined_oscillator;
				stream->stream->SetLFO(&description);
			}
		}
	finished:
		*(real *)stream->last_interpolation = interpolation;
		sound_driver_apply_effect_blocks(parameters->effect_data_size, parameters->effect_words);
	}
}

/* a linear gain for all reverbs */
real g_sound_driver_reverb_gain = 1.0f;

/* Converts g_sound_driver_reverb_gain to decibels and adds it to the room, high frequency room,
   reflection and reverb levels before sending the environment to its effect. */
// @retail 0x21ece0
void sound_driver_set_reverb(long effect_index, s_sound_driver_reverb const *reverb)
{
	DSFX_HIGH_LEVEL_EFFECT_DESCRIPTION description;
	description.effectType = DSFX_EFFECT_TYPE_I3DL2REVERB;
	long gain_bits = sound_gain_to_decibels(g_sound_driver_reverb_gain);
	s_decibels gain = *(s_decibels *)&gain_bits;
	description.I3DL2Reverb.lRoom = sound_decibels_to_volume(gain + *(s_decibels const *)&reverb->room);
	description.I3DL2Reverb.lRoomHF = sound_decibels_to_volume(gain + *(s_decibels const *)&reverb->room_hf);
	description.I3DL2Reverb.flRoomRolloffFactor = reverb->room_rolloff;
	description.I3DL2Reverb.flDecayTime = reverb->decay_time;
	description.I3DL2Reverb.flDecayHFRatio = reverb->decay_hf_ratio;
	description.I3DL2Reverb.lReflections = (long)(real_inverse_lerp_clamped(k_sound_silence_db, 10.0f,
		(gain + *(s_decibels const *)&reverb->reflections).value, true) * 7400.0f - k_sound_volume_range);
	description.I3DL2Reverb.flReflectionsDelay = reverb->reflections_delay;
	description.I3DL2Reverb.lReverb = (long)(real_inverse_lerp_clamped(k_sound_silence_db, 20.0f,
		(gain + *(s_decibels const *)&reverb->reverb).value, true) * 8400.0f - k_sound_volume_range);
	description.I3DL2Reverb.flReverbDelay = reverb->reverb_delay;
	description.I3DL2Reverb.flDiffusion = reverb->diffusion * 100.0f;
	description.I3DL2Reverb.flDensity = reverb->density * 100.0f;
	description.I3DL2Reverb.flHFReference = reverb->hf_reference;
	XAudioSetEffectData(effect_index, &description, NULL);
}

/* the effect of the sound processor that makes each of the two reverbs */
PRIVATE long const g_sound_driver_reverb_effect_table[] = { _image_effect_first_reverb, _image_effect_second_reverb };

static __forceinline real sound_occlusion_overlap(s_sound_driver_occlusion const *occlusion, real const *range)
{
	real upper = occlusion->maximum > range[1] ? range[1] : occlusion->maximum;
	real lower = occlusion->minimum > range[0] ? occlusion->minimum : range[0];
	real overlap = upper - lower;
	return overlap > 0.0f ? overlap : 0.0f;
}

static inline long sound_submix_volume(real gain)
{
	gain = 0.0f > gain ? 0.0f : gain > 1.0f ? 1.0f : gain;
	long volume;
	if (gain == 0.0f)
		volume = k_silent_volume;
	else
	{
		volume = (long)(log10(gain) * 2000.0f);
		if (volume < k_silent_volume)
			volume = k_silent_volume;
		else if (volume > 0)
			volume = 0;
	}
	return volume;
}

/* how much of a reverb's range of angles lies in one interval of a speaker's sector */
PRIVATE __forceinline real sound_occlusion_sector_overlap(s_sound_driver_occlusion const *occlusion, real const *const *ranges, long channel, long interval)
{
	real upper = ranges[channel][interval + 1];
	real maximum = occlusion->maximum;
	real lower = ranges[channel][interval];
	real minimum = occlusion->minimum;
	real overlap_end = maximum > upper ? upper : maximum;
	real overlap_start = minimum > lower ? minimum : lower;
	real overlap = overlap_end - overlap_start;
	return overlap > 0.0f ? overlap : 0.0f;
}

/* a linear gain as a volume from k_silent_volume to 0, in hundredths of a decibel */
PRIVATE __forceinline long sound_submix_gain_to_volume(real gain)
{
	long volume;
	real clamped_gain;
	if (0.0f > gain)
		clamped_gain = 0.0f;
	else if (gain > 1.0f)
		clamped_gain = 1.0f;
	else
		clamped_gain = gain;
	if (clamped_gain == 0.0f)
		volume = k_silent_volume;
	else
	{
		volume = (long)(log10(clamped_gain) * 2000.0f);
		if (volume < k_silent_volume)
			volume = k_silent_volume;
		else if (volume > 0)
			volume = 0;
	}
	return volume;
}

// Sends changed room and reverb settings, commits the frame's deferred settings, feeds the streams and restores
// speaker effects that fell out of use. The switches over the stream state, whose cases are all alike, are written
// this way to match the original's code.
// @retail 0x21ee80
void sound_driver_end_frame(void)
{
	if (g_sound_driver_effect_parameters.dirty)
	{
		SOUND_DRIVER_GLOBALS->effects->set_i3dl2(&g_sound_driver_effect_parameters.direct, SOUND_DRIVER_GLOBALS->surround);
		g_sound_driver_effect_parameters.dirty = false;
	}
	for (long group = 0; group < k_sound_driver_reverb_count; group++)
	{
		if (SOUND_DRIVER_GLOBALS->reverb_dirty[group])
		{
			sound_driver_set_reverb(g_sound_driver_reverb_effect_table[group], &SOUND_DRIVER_GLOBALS->reverbs[group]);
			SOUND_DRIVER_GLOBALS->reverb_dirty[group] = false;
		}
		if (SOUND_DRIVER_GLOBALS->occlusion_dirty[group])
		{
			/* The half of the circle around each speaker, as up to three intervals between minus and plus one
			   turn: front left, front right, rear left and rear right. */
			real sectors0[6] = { -0.785398185f, 2.3561945f, 5.49778748f, 6.28318548f, -6.28318548f, -3.92699099f };
			real sectors1[6] = { -2.3561945f, 0.785398185f, 3.92699099f, 6.28318548f, -6.28318548f, -5.49778748f };
			real sectors2[6] = { 0.785398185f, 3.92699099f, -5.49778748f, -2.3561945f, 0.0f, 0.0f };
			real sectors3[6] = { 2.3561945f, 5.49778748f, -3.92699099f, -0.785398185f, 0.0f, 0.0f };
			real const *ranges[4] = { sectors0, sectors1, sectors2, sectors3 };
			real scale = SOUND_DRIVER_GLOBALS->reverb_scales[group];
			s_sound_driver_occlusion const *occlusion = &SOUND_DRIVER_GLOBALS->occlusions[group];
			for (long channel = 0; channel < k_reverb_output_count; channel++)
			{
				real overlap0 = sound_occlusion_sector_overlap(occlusion, ranges, channel, 0);
				real overlap1 = sound_occlusion_sector_overlap(occlusion, ranges, channel, 2);
				real overlap2 = sound_occlusion_sector_overlap(occlusion, ranges, channel, 4);
				real fraction = (overlap2 + overlap1 + overlap0) * 0.318309873f;	/* 1 / pi */
				real offset = occlusion->offset;
				real gain = ((fraction - offset) * occlusion->scale + offset) * scale;
				SOUND_DRIVER_GLOBALS->submix_buffers[group * k_reverb_output_count + channel]->SetVolume(sound_submix_gain_to_volume(gain));
			}
			SOUND_DRIVER_GLOBALS->occlusion_dirty[group] = false;
		}
	}

	SOUND_DRIVER_GLOBALS->direct_sound->CommitDeferredSettings();
	for (long channel = 0; channel < SOUND_DRIVER_GLOBALS->channel_count; )
	{
		s_sound_stream *stream = &SOUND_DRIVER_GLOBALS->channels[channel];
		switch (stream->state)
		{
		case _sound_stream_stopped:
			sound_stream_update(stream);
			break;
		case _sound_stream_no_chunks:
			sound_stream_update(stream);
			break;
		case _sound_stream_one_chunk:
			sound_stream_update(stream);
			break;
		case _sound_stream_two_chunks:
			sound_stream_update(stream);
			break;
		default:
			sound_stream_update(stream);
			break;
		}
		switch (stream->state)
		{
		case _sound_stream_stopped:
			++channel;
			break;
		case _sound_stream_no_chunks:
			++channel;
			break;
		case _sound_stream_one_chunk:
			++channel;
			break;
		case _sound_stream_two_chunks:
			++channel;
			break;
		default:
			++channel;
			break;
		}
	}
	sound_effects_restore_unused();
}

/* the reverb where the listener has no environment */
extern const s_sound_driver_reverb g_sound_driver_default_reverb =
{
	{ 0, 0, 0, 0, 0, 0x80, 0, 0 },
	-100.0f, -100.0f, 0.0f, 1.0f, 1.0f, -100.0f, 0.0f, -100.0f, 0.0f, 1.0f, 1.0f, 5000.0f
};

/* an environment that the listener hears: its reverb, the directions it comes from and how loud it is */
struct s_sound_listener_environment
{
	s_sound_driver_reverb const *reverb;
	s_sound_driver_occlusion occlusion;
	real scale;
};

/* the listener and the environments around it; the driver uses the first two of them */
struct s_sound_listener
{
	point3f position;
	vector3f forward;
	vector3f up;
	byte unknown24[0xc];
	long environment_count;
	s_sound_listener_environment const *environments;
};

static __forceinline bool sound_real_equal(real first, real second, real epsilon)
{
	return fabs(first - second) < epsilon;
}

// Takes over the listener's direction and the environments around it. Reverb settings that differ are marked,
// and sound_driver_end_frame sends them. The position goes to the sound device only while the driver starts
// up.
// @retail 0x220790
void sound_driver_set_listener(s_sound_listener const *listener)
{
	s_sound_driver_globals *globals = SOUND_DRIVER_GLOBALS;
	long environment_count;
	long i;

	if (!globals->is_initialized)
	{
		/* the device's y axis points up, the game's z axis */
		IDirectSound_SetPosition(globals->direct_sound, listener->position.x, listener->position.z, listener->position.y, DS3D_DEFERRED);
		SOUND_DRIVER_GLOBALS->listener_position = listener->position;
	}

	globals = SOUND_DRIVER_GLOBALS;
	if (!(sound_real_equal(listener->forward.i, globals->listener_forward.i, 0.05f) &&
		sound_real_equal(listener->forward.j, globals->listener_forward.j, 0.05f) &&
		sound_real_equal(listener->forward.k, globals->listener_forward.k, 0.05f) &&
		sound_real_equal(listener->up.i, globals->listener_up.i, 0.05f) &&
		sound_real_equal(listener->up.j, globals->listener_up.j, 0.05f) &&
		sound_real_equal(listener->up.k, globals->listener_up.k, 0.05f)) || !globals->is_initialized)
	{
		IDirectSound_SetOrientation(globals->direct_sound,
			listener->forward.i, listener->forward.k, listener->forward.j,
			listener->up.i, listener->up.k, listener->up.j, DS3D_DEFERRED);
		globals = SOUND_DRIVER_GLOBALS;
		globals->listener_forward = listener->forward;
		globals->listener_up = listener->up;
	}

	environment_count = MIN(listener->environment_count, k_sound_driver_reverb_count);

	for (i = 0; i < environment_count; i++)
	{
		s_sound_listener_environment const *environment = &listener->environments[i];

		if (memcmp(environment->reverb, &SOUND_DRIVER_GLOBALS->reverbs[i], sizeof(s_sound_driver_reverb)) != 0 ||
			!SOUND_DRIVER_GLOBALS->is_initialized)
		{
			SOUND_DRIVER_GLOBALS->reverbs[i] = *environment->reverb;
			SOUND_DRIVER_GLOBALS->reverb_dirty[i] = true;
		}
		if (memcmp(&SOUND_DRIVER_GLOBALS->occlusions[i], &environment->occlusion,
				sizeof(s_sound_driver_occlusion)) != 0 ||
			!SOUND_DRIVER_GLOBALS->is_initialized)
		{
			SOUND_DRIVER_GLOBALS->occlusions[i] = environment->occlusion;
			SOUND_DRIVER_GLOBALS->occlusion_dirty[i] = true;
		}
		if (!sound_real_equal(SOUND_DRIVER_GLOBALS->reverb_scales[i], environment->scale, 0.0001f) ||
			!SOUND_DRIVER_GLOBALS->is_initialized)
		{
			SOUND_DRIVER_GLOBALS->reverb_scales[i] = environment->scale;
			SOUND_DRIVER_GLOBALS->occlusion_dirty[i] = true;
		}
	}

	for (i = environment_count; i < k_sound_driver_reverb_count; i++)
	{
		if (memcmp(&g_sound_driver_default_reverb, &SOUND_DRIVER_GLOBALS->reverbs[i],
				sizeof(s_sound_driver_reverb)) != 0 ||
			!SOUND_DRIVER_GLOBALS->is_initialized)
		{
			SOUND_DRIVER_GLOBALS->reverbs[i] = g_sound_driver_default_reverb;
			SOUND_DRIVER_GLOBALS->reverb_dirty[i] = true;
		}
		if (!(fabs(SOUND_DRIVER_GLOBALS->reverb_scales[i]) < 0.0001f) || !SOUND_DRIVER_GLOBALS->is_initialized)
		{
			SOUND_DRIVER_GLOBALS->reverb_scales[i] = 0.0f;
			SOUND_DRIVER_GLOBALS->occlusion_dirty[i] = true;
		}
	}
}

/* how many times the sound processor has been reset, counted by the sound library */
extern "C" DWORD g_dwDirectSoundDeltaPanicCount;

// Reloads effects after a sound processor reset and lets the sound device do its work. A stream out of chunks
// is flushed once the device has finished playing it. The identical cases match the original's code.
// @retail 0x21ec00
void sound_driver_begin_frame(void)
{
	if (SOUND_DRIVER_GLOBALS->last_reset_count != g_dwDirectSoundDeltaPanicCount)
	{
		sound_effects_reload_image();
		memset(SOUND_DRIVER_GLOBALS->reverb_dirty, true, sizeof(SOUND_DRIVER_GLOBALS->reverb_dirty));
		SOUND_DRIVER_GLOBALS->last_reset_count = g_dwDirectSoundDeltaPanicCount;
	}

	DirectSoundDoWork();

	for (long i = 0; i < SOUND_DRIVER_GLOBALS->channel_count; )
	{
		s_sound_stream *stream = sound_driver_channel_get(i);

		if (stream->state == _sound_stream_no_chunks)
		{
			DWORD status;

			stream->stream->GetStatus(&status);
			volatile bool stopped = !((status >> k_stream_playing_status_bit) & 1);
			if (stopped)
			{
				sound_driver_channel_flush(stream);
			}
		}

		switch (stream->state)
		{
		case _sound_stream_stopped:
			i++;
			break;
		case _sound_stream_no_chunks:
			i++;
			break;
		case _sound_stream_one_chunk:
			i++;
			break;
		case _sound_stream_two_chunks:
			i++;
			break;
		default:
			i++;
			break;
		}
	}
}
