// @flags /O2 /arch:SSE /Gr
/* Sound driver channels, their filters and effects, the mix, the listener, reverbs and driver shutdown.
   Each channel plays a stream in chunks. Impulse buffers play short curves into a mix bin,
   one of the device's 32 mixing buses. A send routes a copy of a sound to a mix bin.
   A low-frequency oscillator (LFO) varies pitch or filter cutoff and volume over time.
   Start at sound_driver_begin_frame and sound_driver_end_frame, near the end. For a single channel, start at
   sound_driver_create_channel, which opens its stream, and sound_driver_apply_channel_effects. */

#include "base_definitions.h"
#include "bit_vector.h"
#include <xtl.h>
#include <math.h>
#include "real_math_types.h"
#include <string.h>
#include "sound_driver.h"
#include "sound_stream_codecs.h"
#include "sound_mixbins.h"
#include "x87_round.h"
#include "sound_driver_channels.h"
#include "sound_transmission_and_effects.h"
#include "sound_driver_listener.h"
#include "sound_effect_impulses.h"
#include "network_voice.h"
#include "tag_function.h"
#include "xmemalloc_overrides.h"
#include "sound_gain_curves.h"
#include "clamped_inverse_lerp.h"
#include "sound_random_parameters.h"
#include "sound_effects_image.h"
#include "sound_permutation_timing.h"
#include "layout_checks.h"

CHECK_SIZE(s_sound_driver_globals, 0x2ad8);
CHECK_OFFSET(s_sound_stream, last_interpolation, 0x4);
CHECK_OFFSET(s_sound_driver_globals, direct_sound, 0x2ab0);
CHECK_OFFSET(s_bink_sound_settings, surround, offsetof(s_sound_driver_globals, surround));
CHECK_OFFSET(s_bink_sound_settings, direct_sound, offsetof(s_sound_driver_globals, direct_sound));
CHECK_OFFSET(s_sound_driver_globals, reverbs, 0x2950);

enum
{
	k_sound_channel_words = (k_sound_driver_channel_count + k_bit_vector_dword_mask) / k_bit_vector_dword_bits,
	k_sound_voice_words = (k_sound_driver_voice_count + k_bit_vector_dword_mask) / k_bit_vector_dword_bits
};

/* Which channels are in which state (e_sound_stream_state), a bit for each, and which of the standard voices
   are free. The first and last channels are those of each stream type (e_sound_channel_type). */
struct s_sound_driver_channel_usage
{
	dword channels_by_state[k_sound_stream_state_count][k_sound_channel_words];
	long first_channel[k_sound_channel_type_count];
	long last_channel[k_sound_channel_type_count];
	dword free_voices[k_sound_voice_words];
};

// A packed block holds 64 samples per channel. The WMA decoder supplies stereo PCM frames.
enum
{
	k_stream_sample_rate = 44100,
	k_packed_bits_per_sample = 4,
	k_packed_samples_per_block = 64,
	k_packed_bytes_per_channel = 36,
	k_packed_blocks_per_second = k_stream_sample_rate / k_packed_samples_per_block,
	k_pcm_channels = 2,
	k_pcm_bits_per_sample = 16,
	k_pcm_frame_bytes = 4
};

enum
{
	k_maximum_mixbin_headroom = 7,
	k_maximum_impulse_sample = 0xff	/* impulse buffers hold unsigned bytes */
};

/* Limits of the settings sent to the device: the equalizer's gain coefficients (eq), its quality and the oscillators. */
enum
{
	k_eq_maximum_boost = 0x7fff,
	k_eq_cut_base = 0xc000,
	k_eq_maximum_cut = 0xdfff,
	k_filter_maximum_quality = 7,
	k_lfo_maximum_delay = 0xffff,
	k_lfo_maximum_delta = 0x3ff,
	k_lfo_minimum_modulation = -128,
	k_lfo_maximum_modulation = 127,
	k_lfo_maximum_amplitude = 128
};

#define k_eq_exponent_per_db 0.115129255f
#define k_eq_coefficient_scale 8192.0f
#define k_device_pitch_steps_per_octave_real 4096.0f
#define k_pitch_log_two 0.6931472f
#define k_impulse_curve_step 0.001f
#define k_impulse_sample_scale 255.0f
#define k_lfo_pitch_scale 128.0f
#define k_lfo_cutoff_scale 16.0f
#define k_lfo_amplitude_scale 16.0f
#define k_filter_interpolation_threshold 0.0001f
#define k_listener_direction_threshold 0.05f
#define k_reverb_fade_threshold 0.0001f
/* The device takes volumes in hundredths of a decibel. The two ranges run from -64 decibels to the maximum. */
#define k_volume_units_per_decade 2000.0f
#define k_maximum_reflections_db 10.0f
#define k_maximum_reverb_db 20.0f
#define k_reflections_volume_range 7400.0f
#define k_reverb_volume_range 8400.0f

enum
{
	k_silent_volume = -6400,	/* -64 decibels */
	k_stream_playing_status_bit = 16,	/* in a stream's status, set while the device plays it */
	/* the two low-frequency oscillators of a channel: one for its filter and amplitude, one for its pitch */
	k_combined_oscillator = 0,
	k_pitch_oscillator = 1
};
#define k_lfo_delay_steps_per_second 1500.0f
#define k_lfo_steps_per_hertz 43.690666f

void __stdcall sound_driver_stream_callback(LPVOID stream_context, LPVOID completed_chunk, DWORD status);

#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define PIN(n, floor, ceiling) ((n) < (floor) ? (floor) : ((n) > (ceiling) ? (ceiling) : (n)))

// Returns the stream assigned to this driver channel.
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

/* Stops a channel's stream at once from any state and releases its chunks. The flushing flag keeps the callback
   from submitting more data meanwhile. The unused status read matches the original's code. */
static inline void sound_driver_channel_halt(s_sound_stream *stream)
{
	DWORD status;

	stream->flushing = 1;
	stream->stream->GetStatus(&status);
	sound_driver_channel_flush(stream);
}

// Converts equalizer gain in dB to a device coefficient. Boosts give 0 to 0x7fff,
// cuts 0xc001 to 0xdfff. Tiny cuts truncate to zero. On the console, conversion
// overflow makes the cut calculation wrap and return 0xc000.
// @retail 0x21e330
long sound_filter_eq_gain_coefficient(real decibels)
{
	long gain_delta = real_truncate((real)((exp(decibels * k_eq_exponent_per_db) - 1.0f) * k_eq_coefficient_scale));
	if (gain_delta >= 0)
	{
		if (gain_delta > k_eq_maximum_boost)
		{
			return k_eq_maximum_boost;
		}
		return gain_delta;
	}
	else
	{
		long cut = k_eq_cut_base - gain_delta;

		if (cut < k_eq_cut_base)
		{
			return k_eq_cut_base;
		}
		return cut > k_eq_maximum_cut ? k_eq_maximum_cut : cut;
	}
}

// Replaces the driver's effect sends or sets up the same ones again. In either case it applies the
// current mix and room settings.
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
	effects->initialize(globals->direct_effect_levels, globals->effect_mixbins, globals->surround);
	SOUND_DRIVER_GLOBALS->effects->set_i3dl2(&g_sound_driver_effect_parameters.direct, SOUND_DRIVER_GLOBALS->surround);
}

// Fills in the wave format and the codec of a stream type (e_sound_channel_type). The packed data (ADPCM) of mono
// and stereo sounds goes to the sound device as it is. WMA is stereo that the codec decodes first.
// @retail 0x21e410
void sound_driver_get_stream_format(long type, XBOXADPCMWAVEFORMAT *format, c_sound_stream_codec **codec)
{
	if (type != _sound_channel_type_wma)
	{
		WORD channels;

		format->wfx.wFormatTag = WAVE_FORMAT_XBOX_ADPCM;
		format->wfx.wBitsPerSample = k_packed_bits_per_sample;
		channels = (WORD)(type == _sound_channel_type_stereo ? 2.0f : 1.0f);
		format->wfx.nChannels = channels;
		format->wfx.nSamplesPerSec = k_stream_sample_rate;
		format->wfx.cbSize = (long)sizeof(format->wSamplesPerBlock);
		format->wSamplesPerBlock = k_packed_samples_per_block;
		format->wfx.nBlockAlign = channels * k_packed_bytes_per_channel;
		format->wfx.nAvgBytesPerSec = format->wfx.nBlockAlign * k_packed_blocks_per_second;
		*codec = (c_sound_stream_codec *)&g_sound_stream_adpcm_codec;
	}
	else
	{
		format->wfx.wFormatTag = WAVE_FORMAT_PCM;
		format->wfx.nChannels = k_pcm_channels;
		format->wfx.nSamplesPerSec = k_stream_sample_rate;
		format->wfx.nAvgBytesPerSec = k_stream_sample_rate * k_pcm_frame_bytes;
		format->wfx.nBlockAlign = k_pcm_frame_bytes;
		format->wfx.wBitsPerSample = k_pcm_bits_per_sample;
		format->wfx.cbSize = 0;
		*codec = (c_sound_stream_codec *)&g_sound_stream_wma_codec;
	}
}

// Creates the channel's stream and returns true if the device creates it successfully.
// The stream can hold two packets at a time.
// @retail 0x21f4e0
bool sound_driver_create_channel(long channel_index, long type)
{
	s_sound_stream *stream = sound_driver_channel_get(channel_index);
	c_sound_stream_codec *codec = NULL;
	DSSTREAMDESC description;
	XBOXADPCMWAVEFORMAT format;

	memset(&description, 0, sizeof(description));
	sound_driver_get_stream_format(type, &format, &codec);
	description.lpwfxFormat = &format.wfx;
	description.dwFlags = 0;
	description.dwMaxAttachedPackets = k_maximum_stream_chunks;
	description.lpfnCallback = sound_driver_stream_callback;
	description.lpvContext = (LPVOID)channel_index;
	return sound_stream_create(stream, codec, &description, (short)type);
}

// Gives a finished packet's chunk back to the codec, even after a failure. After a success it also tries to feed
// the stream again unless it is flushing or on its last chunk. The device calls this with the channel index as
// stream_context. Invalid indices and packets without chunks, including WMA packets, are ignored.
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

// Pauses both impulse buffers.
// @retail 0x21f570
void sound_driver_pause_impulses(void)
{
	long i;

	for (i = 0; i < k_sound_driver_impulse_count; i++)
	{
		IDirectSoundBuffer_Pause(SOUND_DRIVER_GLOBALS->impulse_buffers[i], DSBPAUSE_PAUSE);
	}
}

// Lets both impulse buffers go on after a pause.
// @retail 0x21f5a0
void sound_driver_resume_impulses(void)
{
	long i;

	for (i = 0; i < k_sound_driver_impulse_count; i++)
	{
		IDirectSoundBuffer_Pause(SOUND_DRIVER_GLOBALS->impulse_buffers[i], DSBPAUSE_RESUME);
	}
}

// Sets how much headroom one of the 32 mix bins keeps against clipping, clamped to 0 through 7. Only scripts use it.
// @retail 0x21f490
void sound_driver_set_mixbin_headroom(long mixbin, long headroom)
{
	if (PIN(mixbin, 0, k_mixbin_count - 1) == mixbin)
	{
		IDirectSound_SetMixBinHeadroom(SOUND_DRIVER_GLOBALS->direct_sound, mixbin, PIN(headroom, 0, k_maximum_mixbin_headroom));
	}
}

// Starts the active streams of one looping sound controller at the same moment.
// A controller groups sounds that must start together.
// @retail 0x21f430
void __stdcall sound_driver_synchronize_controller_streams(long controller_index)
{
	s_sound_driver_globals *globals = SOUND_DRIVER_GLOBALS;
	bool have_streams = false;
	long i;

	for (i = 0; i < globals->channel_count; i++)
	{
		if (globals->channels[i].controller_index == controller_index &&
			globals->channels[i].state != _sound_stream_stopped)
		{
			IDirectSoundStream_Pause(globals->channels[i].stream, DSSTREAMPAUSE_SYNCHPLAYBACK);
			globals = SOUND_DRIVER_GLOBALS;
			have_streams = true;
		}
	}
	if (have_streams)
	{
		IDirectSound_SynchPlayback(globals->direct_sound);
	}
}

// Returns the frequency ratio of a pitch in device steps, 1 for zero steps and 2 for an octave.
static inline real sound_pitch_ratio(long steps)
{
	real octaves = steps / k_device_pitch_steps_per_octave_real;

	return (real)exp(octaves * k_pitch_log_two);
}

// Returns playback speed relative to normal (1), undoing the sample rate adjustment
// and ignoring the pitch oscillator.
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

// Reports the channels in each state, the range for each stream type and the standard voices that no active
// stream uses. Playback also checks its own reservations before assigning a channel or voice buffer.
// The last word of free_voices can have spare bits set beyond the standard voice count.
// @retail 0x21f360
void __stdcall sound_driver_get_channel_usage(s_sound_driver_channel_usage *usage)
{
	s_sound_driver_globals *globals = SOUND_DRIVER_GLOBALS;
	long i;

	memset(usage, 0, sizeof(*usage));
	// Start with all standard voices free. Even paused streams claim their assigned voices.
	memset(usage->free_voices, 0xff,
		((globals->standard_voice_count + k_bit_vector_dword_mask) >> k_bit_vector_dword_shift) * sizeof(dword));
	for (i = 0; i < globals->channel_count; i++)
	{
		s_sound_stream *stream = &globals->channels[i];
		dword *by_state = usage->channels_by_state[stream->state];

		by_state[i >> k_bit_vector_dword_shift] |= 1 << (i & k_bit_vector_dword_mask);
		if (stream->voice_index != k_sound_driver_no_voice && stream->state != _sound_stream_stopped)
		{
			char voice_index = stream->voice_index;
			dword *free_voices = usage->free_voices;

			free_voices[voice_index >> k_bit_vector_dword_shift] &= ~(1 << (voice_index & k_bit_vector_dword_mask));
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
// A channel with a controller pauses for a synchronized start.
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
	sound_stream_set_envelope(stream, k_channel_envelope_seconds, k_channel_envelope_seconds);
}

// Stops every channel at once and releases its chunks.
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

// Copies the mix and sets up the effect sends again.
// @retail 0x21f6d0
void __stdcall sound_driver_apply_mix(dword const *direct_levels, dword const *split_levels, void const *settings)
{
	s_sound_driver_globals *globals = SOUND_DRIVER_GLOBALS;

	globals->direct_effect_levels[_front_level] = direct_levels[_front_level];
	globals->direct_effect_levels[_rear_level] = direct_levels[_rear_level];
	globals->split_effect_levels[_front_level] = split_levels[_front_level];
	globals->split_effect_levels[_rear_level] = split_levels[_rear_level];
	memcpy(globals->effect_settings, settings, sizeof(globals->effect_settings));
	sound_driver_set_effects(globals->effects);
}

// Rewinds an impulse buffer at full volume and fills it with the curve if that is a new one. Only a new identifier
// makes the driver pause the buffer, sample the curve from 0 through 0.999 in steps of 0.001 and resume playback.
// Both buffers feed _mixbin_impulse whatever valid bin is requested.
// @retail 0x21f720
void __stdcall sound_driver_trigger_impulse(s_looping_impulse_parameters const *impulse)
{
	// The curve lookup uses a local copy of the impulse pointer after device calls to match the original's code.
	s_looping_impulse_parameters const *parameters = impulse;

	if (PIN(parameters->mixbin, 0, k_mixbin_count - 1) == parameters->mixbin &&
		PIN(parameters->index, 0, k_sound_driver_impulse_count - 1) == parameters->index)
	{
		long index = parameters->index;
		LPDIRECTSOUNDBUFFER buffer = SOUND_DRIVER_GLOBALS->impulse_buffers[index];

		if (parameters->identifier != SOUND_DRIVER_GLOBALS->impulse_ids[index])
		{
			byte *samples;
			DWORD size;
			dword i;

			IDirectSoundBuffer_Pause(buffer, DSBPAUSE_PAUSE);
			IDirectSoundBuffer_Lock(buffer, 0, k_sound_driver_impulse_buffer_size, (LPVOID *)&samples, &size, NULL, NULL, 0);
			for (i = 0; i < size; i++)
			{
				real curve_gain = tag_function_evaluate(parameters->data, (long)i * k_impulse_curve_step, 0.0f);
				byte level = (byte)real_to_long(curve_gain * k_impulse_sample_scale);
				// The original narrows to a byte before the upper limit test.
				samples[i] = level > k_maximum_impulse_sample ? k_maximum_impulse_sample : level;
			}
			IDirectSoundBuffer_Pause(buffer, DSBPAUSE_RESUME);
			SOUND_DRIVER_GLOBALS->impulse_ids[index] = parameters->identifier;
		}
		IDirectSoundBuffer_SetCurrentPosition(buffer, 0);
		IDirectSoundBuffer_SetVolume(buffer, 0);
	}
}

// This view of c_wma_codec in sound_stream_codecs.cpp exposes only the method used here at shutdown.
// The #define gives the view the name c_wma_codec, so that the call reaches the method defined in that file.
#define c_wma_codec_release_view c_wma_codec
class c_wma_codec_release_view
{
public:
	void release_decoder();
};
#undef c_wma_codec_release_view

// Shuts down the sound driver. It stops all channels before releasing the streams, voices and sound device.
// Stopping a WMA channel releases its decoder.
// @retail 0x21eae0
void sound_driver_dispose(void)
{
	sound_driver_stop_all_channels();

	// Both array tests are always true for a live driver. The original tests the addresses.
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

/* A sound processor parameter block. Each set bit of effect_mask selects an effect.
   The offset into the effect state and the payload size are in bytes. */
struct s_sound_effect_data
{
	dword effect_mask;
	byte flags;	/* e_sound_effect_data_flag */
	byte unused_header_bytes[3];
	word offset;
	word size;
	byte parameters[sizeof(dword)];	/* first word of a variable-length payload */
};

CHECK_OFFSET(s_sound_effect_data, parameters, 0xc);

enum
{
	k_effect_block_header_bytes = offsetof(s_sound_effect_data, parameters),
	k_effect_block_round_up = k_effect_block_header_bytes + sizeof(dword) - 1
};

/* iterates the set bits of a mask */
struct s_bit_iterator
{
	dword mask;
	long index;
};

/* Returns true if the iterator advances to another set bit. Returns false after the last one. */
static inline bool bit_iterator_next(s_bit_iterator *iterator)
{
	for (dword index = iterator->index + 1; index < k_bit_vector_dword_bits; index++)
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

/* the block that starts i words after the component count at the head of the buffer */
#define EFFECT_DATA(i) ((s_sound_effect_data const *)&buffer[(i) + 1])

// Applies enabled blocks to the sound processor and marks their effects as used this frame.
// The first word counts components. The four-speaker component supplies four blocks. Other components supply
// one each, so the byte count ends the scan.
// @retail 0x21f960
void sound_driver_apply_effect_blocks(dword size, dword const *buffer)
{
	if (buffer && size)
	{
		struct
		{
			s_bit_iterator effect_bit_iterator;
			dword parameter_byte_count;
			dword parameter_offset;
			long payload_word_count;
		} scan;
		scan.payload_word_count = (size - (long)sizeof(*buffer)) >> k_effect_word_shift;

		for (long word_offset = 0; word_offset < scan.payload_word_count;
			word_offset += (EFFECT_DATA(word_offset)->size + k_effect_block_round_up) >> k_effect_word_shift)
		{
			if (!(EFFECT_DATA(word_offset)->flags & _sound_effect_data_skipped_flag))
			{
				// Several processor effects can share a single block.
				scan.effect_bit_iterator.mask = EFFECT_DATA(word_offset)->effect_mask;
				scan.effect_bit_iterator.index = NONE;
				while (bit_iterator_next(&scan.effect_bit_iterator))
				{
					long effect_index = scan.effect_bit_iterator.index;

					if (EFFECT_DATA(word_offset)->flags & _sound_effect_data_whole_effect_flag)
					{
						XAudioSetEffectData(effect_index,
							(LPCDSFX_HIGH_LEVEL_EFFECT_DESCRIPTION)EFFECT_DATA(word_offset)->parameters, NULL);
					}
					else
					{
						// A full description always goes through. Partial settings must fit and differ from the current state.
						scan.parameter_byte_count = EFFECT_DATA(word_offset)->size;
						scan.parameter_offset = EFFECT_DATA(word_offset)->offset;
						if ((dword)(EFFECT_DATA(word_offset)->offset + EFFECT_DATA(word_offset)->size) <=
							g_sound_effects_image->description->aEffectMaps[effect_index].dwStateSize * (long)sizeof(dword) &&
							memcmp(EFFECT_DATA(word_offset)->parameters,
								(byte *)g_sound_effects_image->description->aEffectMaps[effect_index].lpvStateSegment +
								scan.parameter_offset, scan.parameter_byte_count) != 0)
						{
							IDirectSound_SetEffectData(SOUND_DRIVER_GLOBALS->direct_sound, effect_index, scan.parameter_offset,
								EFFECT_DATA(word_offset)->parameters, scan.parameter_byte_count, DSFX_IMMEDIATE);
						}
					}
				}

				// Even unchanged or oversized partial settings count as use.
				g_sound_effects_image->used_this_frame |= (word)EFFECT_DATA(word_offset)->effect_mask;
			}
		}
	}
}

/* What a channel's filter does with its two pairs of frequency and gain. */
enum e_sound_filter_mode
{
	_sound_filter_equalizer,
	_sound_filter_low_pass,
	_sound_filter_both	/* low pass with the first pair and equalizer with the second, only for mono channels */
};

// A channel's filter: two pairs of frequency in hertz and gain in decibels, from which the driver makes the device's
// four coefficients.
struct s_sound_filter_parameters
{
	long mode;	/* e_sound_filter_mode */
	long quality;	/* of the equalizer, 0 to 7 */
	s_sound_random_parameter frequencies_and_gains[4];	/* first frequency, first gain, second frequency, second gain */
};

// The pitch oscillator and the combined oscillator use the third parameter differently.
enum e_sound_lfo_parameter
{
	_lfo_delay = 0,
	_lfo_frequency = 1,
	_lfo_pitch_depth = 2,
	_lfo_filter_cutoff = 2,
	_lfo_amplitude = 3,
	k_lfo_parameter_count
};

// The settings of one oscillator, by e_sound_lfo_parameter.
struct s_sound_lfo_parameters
{
	s_sound_random_parameter values[k_lfo_parameter_count];
};

// The filter, the two oscillators and the effect blocks that sound_driver_apply_channel_effects gives a channel.
// The filter and both oscillators are optional. They draw from one random sequence.
// Playback clears the two unused words when it loads the defaults. The driver skips them.
// The same words appear in s_sound_playback_effects.
// The driver reads the data and byte count of s_sound_effect_buffer as unsigned words.
struct s_sound_channel_parameters
{
	dword seed;	/* of the random sequence */
	real interpolation;	/* blends each setting between its two bounds */
	long unused_playback_words[2];
	s_sound_filter_parameters const *filter;
	s_sound_lfo_parameters const *pitch_lfo;
	s_sound_lfo_parameters const *combined_lfo;
	dword effect_words[k_sound_effect_word_count];
	dword effect_data_size;
};

CHECK_OFFSET(s_sound_channel_parameters, effect_data_size, 0x41c);

// Updates the channel's filter and sends its effect blocks. force stands for a new sound, which also sets both
// oscillators and clears unused settings. Later updates skip the filter if interpolation has barely changed. The
// volatile accesses are there to match the original's code. NULL parameters change nothing.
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
		channel_type = stream->channel_type;

		s_sound_filter_parameters const *filter = parameters->filter;
		if (filter)
		{
			if (!force && fabs(parameters->interpolation - stream->last_interpolation) < k_filter_interpolation_threshold)
				goto finished;
			DSFILTERDESC description = {0};
			real first_frequency = sound_evaluate_random_parameter(&filter->frequencies_and_gains[0], &seed, interpolation);
			real first_gain = sound_evaluate_random_parameter(&filter->frequencies_and_gains[1], &seed, interpolation);
			real second_frequency = sound_evaluate_random_parameter(&filter->frequencies_and_gains[2], &seed, interpolation);
			real second_gain = sound_evaluate_random_parameter(&filter->frequencies_and_gains[3], &seed, interpolation);

			// Only a mono stream can combine the low pass and equalizer in one filter.
			switch (filter->mode)
			{
			case _sound_filter_equalizer:
				*(volatile DWORD *)&description.dwMode = DSFILTER_MODE_PARAMEQ;
				{
					long quality = *(long volatile const *)&filter->quality;
					description.dwQCoefficient = PIN(quality, 0, k_filter_maximum_quality);
				}
				description.adwCoefficients[0] = sound_filter_frequency_coefficient(first_frequency);
				description.adwCoefficients[1] = sound_filter_eq_gain_coefficient(first_gain);
				description.adwCoefficients[2] = sound_filter_frequency_coefficient(second_frequency);
				description.adwCoefficients[3] = sound_filter_eq_gain_coefficient(second_gain);
				break;
			case _sound_filter_low_pass:
				description.dwMode = DSFILTER_MODE_DLS2;
				description.adwCoefficients[0] = sound_filter_frequency_coefficient(first_frequency);
				description.adwCoefficients[1] = sound_filter_gain_coefficient(first_gain);
				description.adwCoefficients[2] = sound_filter_frequency_coefficient(second_frequency);
				description.adwCoefficients[3] = sound_filter_gain_coefficient(second_gain);
				break;
			case _sound_filter_both:
				if (channel_type != _sound_channel_type_mono)
					goto filter_finished;
				*(volatile DWORD *)&description.dwMode = DSFILTER_MODE_MULTI;
				{
					long quality = *(long volatile const *)&filter->quality;
					description.dwQCoefficient = PIN(quality, 0, k_filter_maximum_quality);
				}
				description.adwCoefficients[0] = sound_filter_frequency_coefficient(first_frequency);
				description.adwCoefficients[1] = sound_filter_gain_coefficient(first_gain);
				description.adwCoefficients[2] = sound_filter_frequency_coefficient(second_frequency);
				description.adwCoefficients[3] = sound_filter_eq_gain_coefficient(second_gain);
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
			// A new sound sets the pitch oscillator once, using the same random sequence as the filter.
			s_sound_lfo_parameters const *pitch = parameters->pitch_lfo;
			if (pitch)
			{
				DSLFODESC description = {0};
				description.dwLFO = k_pitch_oscillator;
				real delay = sound_evaluate_random_parameter(&pitch->values[_lfo_delay], &seed, interpolation);
				real frequency = sound_evaluate_random_parameter(&pitch->values[_lfo_frequency], &seed, interpolation);
				real pitch_depth = sound_evaluate_random_parameter(&pitch->values[_lfo_pitch_depth], &seed, interpolation);
				long steps = real_truncate(delay * k_lfo_delay_steps_per_second);
				description.dwDelay = PIN(steps, 0, k_lfo_maximum_delay);
				steps = real_truncate(frequency * k_lfo_steps_per_hertz);
				description.dwDelta = PIN(steps, 0, k_lfo_maximum_delta);
				steps = real_truncate(pitch_depth * k_lfo_pitch_scale);
				description.lPitchModulation = PIN(steps, k_lfo_minimum_modulation, k_lfo_maximum_modulation);
				stream->stream->SetLFO(&description);
				pitch_set = true;
			}

			// Cutoff and amplitude share a second oscillator.
			s_sound_lfo_parameters const *combined = parameters->combined_lfo;
			if (combined)
			{
				DSLFODESC description = {0};
				description.dwLFO = k_combined_oscillator;
				real delay = sound_evaluate_random_parameter(&combined->values[_lfo_delay], &seed, interpolation);
				real frequency = sound_evaluate_random_parameter(&combined->values[_lfo_frequency], &seed, interpolation);
				real cutoff = sound_evaluate_random_parameter(&combined->values[_lfo_filter_cutoff], &seed, interpolation);
				real amplitude = sound_evaluate_random_parameter(&combined->values[_lfo_amplitude], &seed, interpolation);
				long steps = real_truncate(delay * k_lfo_delay_steps_per_second);
				description.dwDelay = PIN(steps, 0, k_lfo_maximum_delay);
				steps = real_truncate(frequency * k_lfo_steps_per_hertz);
				description.dwDelta = PIN(steps, 0, k_lfo_maximum_delta);
				steps = real_truncate(cutoff * k_lfo_cutoff_scale);
				description.lFilterCutOffRange = PIN(steps, k_lfo_minimum_modulation, k_lfo_maximum_modulation);
				steps = real_truncate(amplitude * k_lfo_amplitude_scale);
				description.lAmplitudeModulation = PIN(steps, k_lfo_minimum_modulation, k_lfo_maximum_amplitude);
				stream->stream->SetLFO(&description);
				combined_set = true;
			}

			// Unused filters and oscillators are cleared when a new sound starts.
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
		// Processor blocks still apply when the channel filter was unchanged.
		stream->last_interpolation = interpolation;
		sound_driver_apply_effect_blocks(parameters->effect_data_size, parameters->effect_words);
	}
}

/* a linear gain for all reverbs */
real g_sound_driver_reverb_gain = 1.0f;

/* Sends the reverb of an environment to one of the sound processor's two reverb effects. The room, high frequency
   room, reflection and reverb levels are changed by g_sound_driver_reverb_gain, converted to decibels. */
// @retail 0x21ece0
void sound_driver_set_reverb(long effect_index, s_sound_driver_reverb const *reverb)
{
	DSFX_HIGH_LEVEL_EFFECT_DESCRIPTION description;
	description.effectType = DSFX_EFFECT_TYPE_I3DL2REVERB;
	// The casts treat the stored bits as decibels without converting the levels again.
	long gain_bits = sound_gain_to_decibels(g_sound_driver_reverb_gain);
	s_decibels gain = *(s_decibels *)&gain_bits;
	description.I3DL2Reverb.lRoom = sound_decibels_to_volume(gain + *(s_decibels const *)&reverb->room);
	description.I3DL2Reverb.lRoomHF = sound_decibels_to_volume(gain + *(s_decibels const *)&reverb->room_hf);
	description.I3DL2Reverb.flRoomRolloffFactor = reverb->room_rolloff;
	description.I3DL2Reverb.flDecayTime = reverb->decay_time;
	description.I3DL2Reverb.flDecayHFRatio = reverb->decay_hf_ratio;
	description.I3DL2Reverb.lReflections = (long)(real_inverse_lerp_clamped(k_sound_silence_db, k_maximum_reflections_db,
		(gain + *(s_decibels const *)&reverb->reflections).value, true) * k_reflections_volume_range - k_sound_volume_range);
	description.I3DL2Reverb.flReflectionsDelay = reverb->reflections_delay;
	description.I3DL2Reverb.lReverb = (long)(real_inverse_lerp_clamped(k_sound_silence_db, k_maximum_reverb_db,
		(gain + *(s_decibels const *)&reverb->reverb).value, true) * k_reverb_volume_range - k_sound_volume_range);
	description.I3DL2Reverb.flReverbDelay = reverb->reverb_delay;
	// The device takes diffusion and density in percent.
	description.I3DL2Reverb.flDiffusion = reverb->diffusion * 100.0f;
	description.I3DL2Reverb.flDensity = reverb->density * 100.0f;
	description.I3DL2Reverb.flHFReference = reverb->hf_reference;
	XAudioSetEffectData(effect_index, &description, NULL);
}

/* the effect of the sound processor that makes each of the two reverbs */
PRIVATE long const g_sound_driver_reverb_effect_table[] =
{
	_image_effect_first_reverb, _image_effect_second_reverb
};

/* Returns the overlap in radians between the reverb's range of angles and one interval
   of the speaker's sector. Returns zero if they do not overlap. */
PRIVATE __forceinline real sound_speaker_sector_overlap(s_sound_portal_angles const *angles,
	real const *const *ranges, long speaker, long interval)
{
	real upper = ranges[speaker][interval + 1];
	real maximum = angles->upper_azimuth;
	real lower = ranges[speaker][interval];
	real minimum = angles->lower_azimuth;
	real overlap_end = maximum > upper ? upper : maximum;
	real overlap_start = minimum > lower ? minimum : lower;
	real overlap = overlap_end - overlap_start;
	return overlap > 0.0f ? overlap : 0.0f;
}

/* Converts linear gain to a device volume from k_silent_volume to 0, in hundredths of a decibel.
   Clamps the gain to 0 through 1 before conversion. */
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
		volume = (long)(log10(clamped_gain) * k_volume_units_per_decade);
		if (volume < k_silent_volume)
			volume = k_silent_volume;
		else if (volume > 0)
			volume = 0;
	}
	return volume;
}

// Sector endpoints in radians. Each speaker covers half a turn, repeated across the wrap.
#define k_sector_45_degrees 0.7853982f
#define k_sector_135_degrees 2.3561945f
#define k_sector_225_degrees 3.926991f
#define k_sector_315_degrees 5.4977875f
#define k_sector_360_degrees 6.2831855f
#define k_inverse_sector_width 0.31830987f

enum
{
	k_sector_endpoint_count = 6,
	k_first_interval = 0,
	k_second_interval = 2,
	k_third_interval = 4
};

// Sends changed room and reverb settings, commits the frame's deferred settings, feeds the streams and restores
// speaker effects that fell out of use. The switches over the stream state, whose cases are all alike, are written
// this way to match the original's code.
// @retail 0x21ee80
void sound_driver_end_frame(void)
{
	// Refresh the shared effect sends before updating individual environments.
	if (g_sound_driver_effect_parameters.dirty)
	{
		SOUND_DRIVER_GLOBALS->effects->set_i3dl2(&g_sound_driver_effect_parameters.direct, SOUND_DRIVER_GLOBALS->surround);
		g_sound_driver_effect_parameters.dirty = false;
	}

	// A change in direction or fade can alter the speaker levels without changing the reverb.
	for (long reverb_index = 0; reverb_index < k_sound_driver_reverb_count; reverb_index++)
	{
		if (SOUND_DRIVER_GLOBALS->reverb_dirty[reverb_index])
		{
			sound_driver_set_reverb(g_sound_driver_reverb_effect_table[reverb_index],
				&SOUND_DRIVER_GLOBALS->reverbs[reverb_index]);
			SOUND_DRIVER_GLOBALS->reverb_dirty[reverb_index] = false;
		}
		if (SOUND_DRIVER_GLOBALS->reverb_volumes_dirty[reverb_index])
		{
			// Each pair bounds one interval. The rear speakers need only two intervals.
			real front_left[k_sector_endpoint_count] =
			{
				-k_sector_45_degrees, k_sector_135_degrees,
				k_sector_315_degrees, k_sector_360_degrees,
				-k_sector_360_degrees, -k_sector_225_degrees
			};
			real front_right[k_sector_endpoint_count] =
			{
				-k_sector_135_degrees, k_sector_45_degrees,
				k_sector_225_degrees, k_sector_360_degrees,
				-k_sector_360_degrees, -k_sector_315_degrees
			};
			real rear_left[k_sector_endpoint_count] =
			{
				k_sector_45_degrees, k_sector_225_degrees,
				-k_sector_315_degrees, -k_sector_135_degrees,
				0.0f, 0.0f
			};
			real rear_right[k_sector_endpoint_count] =
			{
				k_sector_135_degrees, k_sector_315_degrees,
				-k_sector_225_degrees, -k_sector_45_degrees,
				0.0f, 0.0f
			};
			real const *ranges[k_reverb_output_count] =
			{
				front_left, front_right, rear_left, rear_right
			};

			// A speaker's gain follows the fraction of its sector that the environment's arc covers. angles->scale
			// multiplies the difference between that fraction and angles->offset, and then the offset is added again.
			// The environment's fade multiplies the result.
			real fade = SOUND_DRIVER_GLOBALS->reverb_fades[reverb_index];
			s_sound_portal_angles const *angles = &SOUND_DRIVER_GLOBALS->reverb_angles[reverb_index];
			for (long speaker = 0; speaker < k_reverb_output_count; speaker++)
			{
				real overlap0 = sound_speaker_sector_overlap(angles, ranges, speaker, k_first_interval);
				real overlap1 = sound_speaker_sector_overlap(angles, ranges, speaker, k_second_interval);
				real overlap2 = sound_speaker_sector_overlap(angles, ranges, speaker, k_third_interval);
				real fraction = (overlap2 + overlap1 + overlap0) * k_inverse_sector_width;
				real offset = angles->offset;
				real gain = ((fraction - offset) * angles->scale + offset) * fade;
				SOUND_DRIVER_GLOBALS->submix_buffers[reverb_index * k_reverb_output_count + speaker]->SetVolume(
					sound_submix_gain_to_volume(gain));
			}
			SOUND_DRIVER_GLOBALS->reverb_volumes_dirty[reverb_index] = false;
		}
	}

	// Commit the pending device changes before submitting more samples.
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

	// Restore speaker effects used last frame but unused this frame.
	sound_effects_restore_unused();
}

// The reverb of a slot without an environment. All four levels fall below the driver's silence floor.
#define k_default_reverb_level_db -100.0f
#define k_default_decay_seconds 1.0f
#define k_default_hf_reference_hz 5000.0f

/* The driver compares the first eight bytes but never sends them. The meaning of 0x80 is unknown. */
extern const s_sound_driver_reverb g_sound_driver_default_reverb =
{
	{ 0, 0, 0, 0, 0, 0x80, 0, 0 },
	k_default_reverb_level_db, k_default_reverb_level_db, 0.0f,
	k_default_decay_seconds, 1.0f,
	k_default_reverb_level_db, 0.0f,
	k_default_reverb_level_db, 0.0f,
	1.0f, 1.0f, k_default_hf_reference_hz
};

// Tells whether two values differ by less than epsilon.
static __forceinline bool sound_real_equal(real current, real previous, real epsilon)
{
	return fabs(current - previous) < epsilon;
}

// Updates the listener's direction and marks changes to the surrounding reverbs for sound_driver_end_frame.
// The device gets the listener's position only at startup.
// @retail 0x220790
void sound_driver_set_listener(s_sound_driver_listener const *listener)
{
	s_sound_driver_globals *globals = SOUND_DRIVER_GLOBALS;
	long environment_count;
	long i;

	if (!globals->is_initialized)
	{
		// The game uses Z for height and the device uses Y.
		IDirectSound_SetPosition(globals->direct_sound, listener->position.x, listener->position.z, listener->position.y, DS3D_DEFERRED);
		SOUND_DRIVER_GLOBALS->listener_position = listener->position;
	}

	// Send both axes together at startup or when any component moves far enough.
	globals = SOUND_DRIVER_GLOBALS;
	if (!(sound_real_equal(listener->forward.i, globals->listener_forward.i, k_listener_direction_threshold) &&
		sound_real_equal(listener->forward.j, globals->listener_forward.j, k_listener_direction_threshold) &&
		sound_real_equal(listener->forward.k, globals->listener_forward.k, k_listener_direction_threshold) &&
		sound_real_equal(listener->up.i, globals->listener_up.i, k_listener_direction_threshold) &&
		sound_real_equal(listener->up.j, globals->listener_up.j, k_listener_direction_threshold) &&
		sound_real_equal(listener->up.k, globals->listener_up.k, k_listener_direction_threshold)) || !globals->is_initialized)
	{
		IDirectSound_SetOrientation(globals->direct_sound,
			listener->forward.i, listener->forward.k, listener->forward.j,
			listener->up.i, listener->up.k, listener->up.j, DS3D_DEFERRED);
		globals = SOUND_DRIVER_GLOBALS;
		globals->listener_forward = listener->forward;
		globals->listener_up = listener->up;
	}

	// Track the room settings and speaker coverage independently for each environment.
	environment_count = MIN(listener->environment_count, k_sound_driver_reverb_count);

	for (i = 0; i < environment_count; i++)
	{
		s_sound_driver_environment const *environment = &listener->environments[i];

		if (memcmp(environment->reverb, &SOUND_DRIVER_GLOBALS->reverbs[i], sizeof(s_sound_driver_reverb)) != 0 ||
			!SOUND_DRIVER_GLOBALS->is_initialized)
		{
			SOUND_DRIVER_GLOBALS->reverbs[i] = *environment->reverb;
			SOUND_DRIVER_GLOBALS->reverb_dirty[i] = true;
		}
		if (memcmp(&SOUND_DRIVER_GLOBALS->reverb_angles[i], &environment->angles,
				sizeof(s_sound_portal_angles)) != 0 ||
			!SOUND_DRIVER_GLOBALS->is_initialized)
		{
			SOUND_DRIVER_GLOBALS->reverb_angles[i] = environment->angles;
			SOUND_DRIVER_GLOBALS->reverb_volumes_dirty[i] = true;
		}
		if (!sound_real_equal(SOUND_DRIVER_GLOBALS->reverb_fades[i], environment->fade, k_reverb_fade_threshold) ||
			!SOUND_DRIVER_GLOBALS->is_initialized)
		{
			SOUND_DRIVER_GLOBALS->reverb_fades[i] = environment->fade;
			SOUND_DRIVER_GLOBALS->reverb_volumes_dirty[i] = true;
		}
	}

	// Silence slots no longer occupied by a listener environment.
	for (i = environment_count; i < k_sound_driver_reverb_count; i++)
	{
		if (memcmp(&g_sound_driver_default_reverb, &SOUND_DRIVER_GLOBALS->reverbs[i],
				sizeof(s_sound_driver_reverb)) != 0 ||
			!SOUND_DRIVER_GLOBALS->is_initialized)
		{
			SOUND_DRIVER_GLOBALS->reverbs[i] = g_sound_driver_default_reverb;
			SOUND_DRIVER_GLOBALS->reverb_dirty[i] = true;
		}
		if (!(fabs(SOUND_DRIVER_GLOBALS->reverb_fades[i]) < k_reverb_fade_threshold) ||
			!SOUND_DRIVER_GLOBALS->is_initialized)
		{
			SOUND_DRIVER_GLOBALS->reverb_fades[i] = 0.0f;
			SOUND_DRIVER_GLOBALS->reverb_volumes_dirty[i] = true;
		}
	}
}

/* how many times the sound library had to restart the console's two signal processors, which then lose their effects */
extern "C" DWORD g_sound_processor_restart_count;

// Starts a frame: services the device and flushes streams that finish playing after running out of chunks.
// After a reset of the sound processor it first reloads the effects image and marks both reverbs to be sent again.
// The driver records the reset even if reloading the effects fails.
// The identical cases stay separate to match the original's code.
// @retail 0x21ec00
void sound_driver_begin_frame(void)
{
	if (SOUND_DRIVER_GLOBALS->last_reset_count != g_sound_processor_restart_count)
	{
		sound_effects_reload_image();
		memset(SOUND_DRIVER_GLOBALS->reverb_dirty, true, sizeof(SOUND_DRIVER_GLOBALS->reverb_dirty));
		SOUND_DRIVER_GLOBALS->last_reset_count = g_sound_processor_restart_count;
	}

	DirectSoundDoWork();

	for (long i = 0; i < SOUND_DRIVER_GLOBALS->channel_count; )
	{
		s_sound_stream *stream = sound_driver_channel_get(i);

		if (stream->state == _sound_stream_no_chunks)
		{
			DWORD status;

			stream->stream->GetStatus(&status);
			// The device status test has its own stack slot to match the original's code.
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
