// @flags /O2 /arch:SSE /Gr
/* Starts the sound driver: opens the sound device, loads the effects image of the sound processor and creates
   the streams, the voices and the buffers that bring effects and reverbs back to the speakers. */

#include "pool_storage.h"
#include "base_definitions.h"
#include "sound_driver.h"
#include "sound_mixbins.h"
#include "globals.h"
#include "crc.h"
#include <float.h>
#include <string.h>
#include "sound_driver_initialization.h"
#include "sound_stream_codecs.h"
#include "sound_driver_static_block.h"
#include "sound_driver_channels.h"
#include "sound_driver_listener.h"
#include "sound_driver_voices_and_fades.h"
#include "layout_checks.h"

enum
{
	k_sound_allocation_mask = 3,	/* four-byte alignment */
	k_speaker_mode_mask = 0xffff,
	k_surround_speaker_mode = 2,
	k_surround_enabled_flag = 0x10000,
	k_default_filter_cutoff_hz = 8000
};

#define k_meters_per_world_unit 3.048f

// The driver stores the bits of the levels in decibels. Half gain is about -6.02 dB.
#define k_half_gain_bits 0xc0c0a8c1
#define k_minus_3_decibels_bits 0xc0400000

struct s_sound_effect_buffers;
struct s_sound_i3dl2_parameters;
struct s_sound_send_parameters;
struct s_sound_mixbin_source;

/* the levels of the sends (sound_stream_codecs.cpp) */
struct s_sound_effect_settings
{
	s_decibels direct_front_level;
	s_decibels direct_rear_level;
	s_decibels split_front_level;
	s_decibels split_rear_level;
	s_decibels mono_send_level;
	s_decibels gain;
	real unknown18;
	s_decibels surround_front_level;
	s_decibels surround_center_level;
	s_decibels stereo_front_level;
	s_decibels stereo_center_level;
	s_decibels stereo_send_level;
	byte unknown30[0x10];
};

// The three effect arrays use separate bases to match the original's code.
// Using one base changes when the driver pointer is reloaded.
#define EFFECT_SETTING_BITS(field) \
	((dword *)SOUND_DRIVER_GLOBALS->effect_settings)[(long)((offsetof(s_sound_effect_settings, field) - \
		offsetof(s_sound_effect_settings, mono_send_level)) / sizeof(dword))]

CHECK_SIZE(s_sound_effect_settings, 0x40);
CHECK_OFFSET(s_sound_effect_settings, mono_send_level, 0x10);
CHECK_OFFSET(s_sound_effect_settings, stereo_send_level, 0x2c);
CHECK_LAYOUT(offsetof(s_sound_driver_globals, effect_settings) - offsetof(s_sound_driver_globals, effect_levels_a) ==
	offsetof(s_sound_effect_settings, mono_send_level));

/* the effects processor, whose methods are in sound_stream_codecs.cpp */
class c_sound_effects
{
public:
	virtual void initialize(s_sound_effect_settings *settings, s_sound_effect_buffers *buffers, bool rear);
	virtual void v1() {}
	virtual void set_i3dl2(s_sound_i3dl2_parameters *parameters, long unused);
	virtual void add_effect_sends(s_sound_send_parameters *parameters, bool rear, long mode, s_mixbin_settings *mixbins);
	virtual void add_send(long mixbin, long mode, s_decibels gain, s_mixbin_settings *mixbins);
	virtual void add_source_mixbins(s_sound_mixbin_source *source, bool rear, long mode, s_mixbin_settings *mixbins);
	virtual void add_sends(s_sound_send_parameters *parameters, long unused, long mode, s_mixbin_settings *mixbins);
	void add_effect_sends_direct(s_sound_send_parameters *parameters, bool rear, long mode, s_mixbin_settings *mixbins);
	void add_effect_sends_split(s_sound_send_parameters *parameters, bool rear, long mode, s_mixbin_settings *mixbins);
	s_sound_effect_settings m_settings;
	s_sound_effect_buffers *m_buffers;
};

c_sound_effects g_sound_driver_effects;

/* sound_system_initialize supplies stream counts and voice counts in mono, stereo, WMA order.
   The driver skips the three per-type voice counts at 0x6 and uses the standard voice count at 0xc. */
struct s_sound_driver_counts
{
	short channels[k_sound_channel_type_count];
	byte per_type_voice_count[k_sound_channel_type_count * sizeof(short)];
	short voices;
};

CHECK_SIZE(c_sound_effects, 0x48);
CHECK_SIZE(s_sound_wma_codec_view, 0x18);
CHECK_OFFSET(s_sound_driver_counts, voices, 0xc);

bool sound_effects_load_image(LPDIRECTSOUND direct_sound);
void sound_effects_create_input_voices(LPDIRECTSOUND direct_sound);
void sound_driver_create_impulse_buffer(LPDIRECTSOUNDBUFFER *buffer_reference);

// Stores the speaker mode in surround. The return value says whether the query succeeded.
PRIVATE __forceinline bool sound_driver_query_surround(void)
{
	DWORD speaker_flags;
	if (FAILED(SOUND_DRIVER_GLOBALS->direct_sound->GetSpeakerConfig(&speaker_flags)))
		return false;
	SOUND_DRIVER_GLOBALS->surround = (speaker_flags & k_speaker_mode_mask) == k_surround_speaker_mode &&
		(speaker_flags & k_surround_enabled_flag);
	return true;
}

// Reserves the driver state and sets up playback. Failure to open the device, load the effects image or
// create a channel or standard voice leads to disposal and a false result.
// @retail 0x21e4b0
bool sound_driver_initialize(s_sound_driver_counts const *counts)
{
	// Reserve the driver state and include its alignment padding in the pool checksum.
	byte *top = (byte *)(g_game_state_block.size + g_game_state_block.base);
	byte *memory = (byte *)(((dword)top + k_sound_allocation_mask) & ~k_sound_allocation_mask);
	long allocated_size = (memory - top) + sizeof(s_sound_driver_globals);
	bool result = false;
	g_game_state_block.size += allocated_size;
	crc32_add_bytes(&g_game_state_block.checksum, &allocated_size, sizeof(allocated_size));
	memset(memory, 0, sizeof(s_sound_driver_globals));
	g_sound_driver_globals = (s_bink_sound_settings *)memory;
	SOUND_DRIVER_GLOBALS->is_initialized = false;

	// The game computes pitch and distance attenuation, so disable device Doppler and rolloff.
	if (SUCCEEDED(DirectSoundCreate(NULL, &SOUND_DRIVER_GLOBALS->direct_sound, NULL)) &&
		SUCCEEDED(SOUND_DRIVER_GLOBALS->direct_sound->GetCaps(&SOUND_DRIVER_GLOBALS->caps)) &&
		SUCCEEDED(SOUND_DRIVER_GLOBALS->direct_sound->SetDistanceFactor(k_meters_per_world_unit, DS3D_IMMEDIATE)) &&
		SUCCEEDED(SOUND_DRIVER_GLOBALS->direct_sound->SetDopplerFactor(0.0f, DS3D_IMMEDIATE)))
	{
		if (sound_driver_query_surround())
		{
			for (long mixbin = 0; mixbin <= k_mixbin_count - 1; mixbin++)
				SOUND_DRIVER_GLOBALS->direct_sound->SetMixBinHeadroom(mixbin, 0);
			SOUND_DRIVER_GLOBALS->direct_sound->SetRolloffFactor(0.0f, DS3D_DEFERRED);
			DirectSoundUseLightHRTF4Channel();

			// Start the listener at the origin and leave sample storage for the WMA codec to allocate later.
			if (sound_effects_load_image(SOUND_DRIVER_GLOBALS->direct_sound))
			{
				s_sound_listener listener;
				memset(&listener, 0, sizeof(listener));
				listener.forward = *g_real_math_forward3d;
				listener.up = *g_real_math_up3d;
				sound_driver_set_listener(&listener);
				result = true;
				sound_driver_static_block_initialize();
				SOUND_WMA_CODEC->stream = 0;
				SOUND_WMA_CODEC->decoded_samples = NULL;
				SOUND_WMA_CODEC->output_capacity = k_wma_packet_size;

				// Channel selection scans one contiguous range of channels per stream type.
				for (long type = 0; type < k_sound_channel_type_count; type++)
				{
					long first_channel = SOUND_DRIVER_GLOBALS->channel_count;
					SOUND_DRIVER_GLOBALS->first_channel[type] = SOUND_DRIVER_GLOBALS->channel_count;
					SOUND_DRIVER_GLOBALS->channel_count += counts->channels[type];
					for (long i = 0; result && i < counts->channels[type]; i++)
					{
						result = result && sound_driver_create_channel(first_channel + i, type);
					}
					SOUND_DRIVER_GLOBALS->last_channel[type] = SOUND_DRIVER_GLOBALS->channel_count - 1;
				}

				// Create the positional voices before connecting the effect inputs.
				short voices = counts->voices;
				SOUND_DRIVER_GLOBALS->voice_count = voices;
				SOUND_DRIVER_GLOBALS->standard_voice_count = voices;
				for (long voice = 0; result && voice < counts->voices; voice++)
					result = result && sound_driver_voice_create_buffer(voice);

				/* The effects image can add a voice after the standard voices. */
				sound_effects_create_input_voices(SOUND_DRIVER_GLOBALS->direct_sound);

				/* Until sound_mix_apply supplies the map's settings, use these defaults.
				   The three arrays form one s_sound_effect_settings, starting at effect_levels_a. */
				SOUND_DRIVER_GLOBALS->effect_levels_a[_front_level] = 0;
				SOUND_DRIVER_GLOBALS->effect_levels_a[_rear_level] = k_half_gain_bits;
				SOUND_DRIVER_GLOBALS->effect_levels_b[_front_level] = 0;
				SOUND_DRIVER_GLOBALS->effect_levels_b[_rear_level] = k_half_gain_bits;
				EFFECT_SETTING_BITS(mono_send_level) = k_half_gain_bits;
				EFFECT_SETTING_BITS(gain) = k_minus_3_decibels_bits;
				EFFECT_SETTING_BITS(unknown18) = k_half_gain_bits;	// Copied into the mix but never read by the sends.
				EFFECT_SETTING_BITS(stereo_send_level) = k_half_gain_bits;

				// Each send has a plain buffer and a positional buffer reading the same mix bin.
				SOUND_DRIVER_GLOBALS->effect_mixbins[0] = _mixbin_left_send;
				SOUND_DRIVER_GLOBALS->effect_mixbins[1] = _mixbin_right_send;
				SOUND_DRIVER_GLOBALS->effect_mixbins[2] = _mixbin_reverb_send;
				for (long send = 0; send < k_sound_effect_send_count; send++)
				{
					long mixbin = SOUND_DRIVER_GLOBALS->effect_mixbins[send];
					LPDIRECTSOUNDBUFFER *spatial_buffer = &SOUND_DRIVER_GLOBALS->effect_buffers_b[send];
					LPDIRECTSOUNDBUFFER *buffer = &SOUND_DRIVER_GLOBALS->effect_buffers_a[send];
					{
						DSBUFFERDESC description;
						memset(&description, 0, sizeof(DSBUFFERDESC));
						description.dwSize = sizeof(description);
						description.dwFlags = DSBCAPS_FXIN2;
						description.dwInputMixBin = mixbin;
						if (SUCCEEDED(SOUND_DRIVER_GLOBALS->direct_sound->CreateSoundBuffer(&description, buffer, NULL)))
							(*buffer)->Play(0, 0, 0);
					}
					{
						DSBUFFERDESC spatial_description;
						memset(&spatial_description, 0, sizeof(DSBUFFERDESC));
						spatial_description.dwSize = sizeof(spatial_description);
						spatial_description.dwFlags = DSBCAPS_FXIN2 | DSBCAPS_CTRL3D;
						spatial_description.dwInputMixBin = mixbin;
						if (SUCCEEDED(SOUND_DRIVER_GLOBALS->direct_sound->CreateSoundBuffer(
							&spatial_description, spatial_buffer, NULL)))
						{
							(*spatial_buffer)->SetMaxDistance(FLT_MAX, DS3D_DEFERRED);
							(*spatial_buffer)->SetMinDistance(FLT_MAX, DS3D_DEFERRED);
							(*spatial_buffer)->Play(0, 0, 0);
						}
					}
				}
				sound_driver_set_effects((c_sound_driver_effects *)&g_sound_driver_effects);

				// Route each reverb to four speakers. sound_driver_end_frame sets their volumes separately.
				long input_mixbins[k_sound_driver_reverb_count * k_reverb_output_count] =
				{
					_mixbin_first_reverb_output, _mixbin_first_reverb_output + 1, _mixbin_first_reverb_output + 2,
					_mixbin_first_reverb_output + 3, _mixbin_first_reverb_output + 4, _mixbin_first_reverb_output + 5,
					_mixbin_first_reverb_output + 6, _mixbin_first_reverb_output + 7
				};
				long output_mixbins[k_reverb_output_count] =
				{
					_mixbin_front_left, _mixbin_front_right, _mixbin_rear_left, _mixbin_rear_right
				};
				for (long group = 0; group < k_sound_driver_reverb_count; group++)
				{
					for (long i = 0; i < k_reverb_output_count; i++)
					{
						LPDIRECTSOUNDBUFFER *buffer = &SOUND_DRIVER_GLOBALS->submix_buffers[group * k_reverb_output_count + i];
						DSBUFFERDESC description;
						memset(&description, 0, sizeof(DSBUFFERDESC));
						description.dwSize = sizeof(description);
						description.dwFlags = DSBCAPS_FXIN2;
						description.dwInputMixBin = input_mixbins[group * k_reverb_output_count + i];
						if (SUCCEEDED(SOUND_DRIVER_GLOBALS->direct_sound->CreateSoundBuffer(&description, buffer, NULL)))
						{
							(*buffer)->SetVolume(0);
							DSMIXBINVOLUMEPAIR pair;
							DSMIXBINS bins;
							pair.dwMixBin = output_mixbins[i];
							pair.lVolume = 0;
							bins.lpMixBinVolumePairs = &pair;
							bins.dwMixBinCount = 1;
							(*buffer)->SetMixBins(&bins);
							(*buffer)->Play(0, 0, 0);
						}
					}
				}

				/* The impulse buffers start silent. The four gains below start at full level. */
				for (long impulse = 0; impulse < k_sound_driver_impulse_count; impulse++)
				{
					sound_driver_create_impulse_buffer(&SOUND_DRIVER_GLOBALS->impulse_buffers[impulse]);
					SOUND_DRIVER_GLOBALS->impulse_ids[impulse] = NONE;
				}
				SOUND_DRIVER_GLOBALS->direct_gain = 1.0f;
				SOUND_DRIVER_GLOBALS->direct_hf_gain = 1.0f;
				SOUND_DRIVER_GLOBALS->reverb_gain = 1.0f;
				SOUND_DRIVER_GLOBALS->volume_d = 1.0f;
				SOUND_DRIVER_GLOBALS->filter_cutoff = k_default_filter_cutoff_hz;
				SOUND_DRIVER_GLOBALS->filter_gain = 0.0f;
			}
		}
	}

	// Release partially created streams and voices if startup failed.
	if (result)
		SOUND_DRIVER_GLOBALS->is_initialized = true;
	else
		sound_driver_dispose();
	return result;
}
