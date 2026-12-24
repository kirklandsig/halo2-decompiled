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
#include <stddef.h>
#include <string.h>

struct s_sound_effect_buffers;
struct s_sound_i3dl2_parameters;
struct s_sound_send_parameters;
struct s_sound_mixbin_source;

/* send levels; s_sound_effect_settings in sound_stream_codecs.cpp names them by their use */
struct s_sound_effect_settings
{
	s_decibels level00;
	s_decibels level04;
	s_decibels level08;
	s_decibels level0c;
	s_decibels level10;
	s_decibels gain;
	real unknown18;
	s_decibels level1c;
	s_decibels level20;
	s_decibels level24;
	s_decibels level28;
	s_decibels level2c;
	byte unknown30[0x10];
};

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

/* the fields of the WMA codec that the start of the driver sets */
struct s_sound_wma_codec_view
{
	void *vtable;
	long stream;
	long field08;
	long field0c;
	long output_capacity;
	void *decoded_samples;
};

class c_wma_codec;
extern c_wma_codec g_sound_stream_wma_codec;

struct s_sound_listener_environment;
struct s_sound_listener
{
	point3f position;
	vector3f forward;
	vector3f up;
	byte unknown24[0xc];
	long environment_count;
	s_sound_listener_environment const *environments;
};

/* How many streams and voices to make. The three stream types are mono and stereo ADPCM and decoded WMA. */
struct s_sound_driver_counts
{
	short channels[3];
	byte unknown06[6];
	short voices;
};

typedef char check_effects_instance_size[sizeof(c_sound_effects) == 0x48 ? 1 : -1];
typedef char check_codec_view_size[sizeof(s_sound_wma_codec_view) == 0x18 ? 1 : -1];
typedef char check_driver_voice_count_offset[offsetof(s_sound_driver_counts, voices) == 0xc ? 1 : -1];

bool sound_effects_load_image(LPDIRECTSOUND direct_sound);
void sound_effects_create_input_voices(LPDIRECTSOUND direct_sound);
void sound_driver_static_block_initialize(void);
void sound_driver_dispose(void);
void sound_driver_set_effects(c_sound_driver_effects *effects);
bool sound_driver_create_channel(long channel_index, long type);
void sound_driver_set_listener(s_sound_listener const *listener);
bool sound_driver_voice_create_buffer(long voice_index);
void sound_driver_create_impulse_buffer(LPDIRECTSOUNDBUFFER *buffer_reference);

// Records whether surround output is available: the low word of the speaker configuration must be 2 and bit
// 0x10000 must be set. The result is false when the device does not tell its configuration.
PRIVATE __forceinline bool sound_driver_query_surround(void)
{
	DWORD speaker_flags;
	if (FAILED(SOUND_DRIVER_GLOBALS->direct_sound->GetSpeakerConfig(&speaker_flags)))
		return false;
	SOUND_DRIVER_GLOBALS->surround = (speaker_flags & 0xffff) == 2 && (speaker_flags & 0x10000);
	return true;
}

// Takes the driver's globals from the static memory pool, opens the sound device and creates everything the
// driver plays through. If the device, the effects image, a stream or a voice fails, it disposes the driver
// and returns false. A world unit is 3.048 meters. The device's own Doppler effect and rolloff are switched
// off, because the game computes pitch and loudness itself.
// @retail 0x21e4b0
bool sound_driver_initialize(s_sound_driver_counts const *counts)
{
	byte *top = (byte *)(g_game_state_block.size + g_game_state_block.base);
	byte *memory = (byte *)(((dword)top + 3) & ~3);
	long allocated_size = (memory - top) + sizeof(s_sound_driver_globals);
	bool result = false;
	g_game_state_block.size += allocated_size;
	crc32_add_bytes(&g_game_state_block.checksum, &allocated_size, sizeof(allocated_size));
	memset(memory, 0, sizeof(s_sound_driver_globals));
	g_sound_driver_globals = (s_bink_sound_settings *)memory;
	SOUND_DRIVER_GLOBALS->is_initialized = false;
	if (SUCCEEDED(DirectSoundCreate(NULL, &SOUND_DRIVER_GLOBALS->direct_sound, NULL)) &&
		SUCCEEDED(SOUND_DRIVER_GLOBALS->direct_sound->GetCaps(&SOUND_DRIVER_GLOBALS->caps)) &&
		SUCCEEDED(SOUND_DRIVER_GLOBALS->direct_sound->SetDistanceFactor(3.048f, DS3D_IMMEDIATE)) &&
		SUCCEEDED(SOUND_DRIVER_GLOBALS->direct_sound->SetDopplerFactor(0.0f, DS3D_IMMEDIATE)))
	{
		if (sound_driver_query_surround())
		{
			for (long mixbin = 0; mixbin <= 31; mixbin++)
				SOUND_DRIVER_GLOBALS->direct_sound->SetMixBinHeadroom(mixbin, 0);
			SOUND_DRIVER_GLOBALS->direct_sound->SetRolloffFactor(0.0f, DS3D_DEFERRED);
			DirectSoundUseLightHRTF4Channel();
			if (sound_effects_load_image(SOUND_DRIVER_GLOBALS->direct_sound))
			{
				s_sound_listener listener;
				memset(&listener, 0, sizeof(listener));
				listener.forward = *g_real_math_forward3d;
				listener.up = *g_real_math_up3d;
				sound_driver_set_listener(&listener);
				result = true;
				sound_driver_static_block_initialize();
				((s_sound_wma_codec_view *)&g_sound_stream_wma_codec)->stream = 0;
				((s_sound_wma_codec_view *)&g_sound_stream_wma_codec)->decoded_samples = NULL;
				((s_sound_wma_codec_view *)&g_sound_stream_wma_codec)->output_capacity = 0x10000;
				for (long type = 0; type < 3; type++)
				{
					long first = SOUND_DRIVER_GLOBALS->channel_count;
					SOUND_DRIVER_GLOBALS->first_channel[type] = SOUND_DRIVER_GLOBALS->channel_count;
					SOUND_DRIVER_GLOBALS->channel_count += counts->channels[type];
					for (long i = 0; result && i < counts->channels[type]; i++)
					{
						result = result && sound_driver_create_channel(first + i, type);
					}
					SOUND_DRIVER_GLOBALS->last_channel[type] = SOUND_DRIVER_GLOBALS->channel_count - 1;
				}
				short voices = counts->voices;
				SOUND_DRIVER_GLOBALS->voice_count = voices;
				SOUND_DRIVER_GLOBALS->standard_voice_count = voices;
				for (long voice = 0; result && voice < counts->voices; voice++)
					result = result && sound_driver_voice_create_buffer(voice);
				sound_effects_create_input_voices(SOUND_DRIVER_GLOBALS->direct_sound);
				/* Levels in decibels, as the bits of reals: 0xc0c0a8c1 is -6.02, half the gain, and
				   0xc0400000 is -3. */
				SOUND_DRIVER_GLOBALS->effect_levels_a[0] = 0;
				SOUND_DRIVER_GLOBALS->effect_levels_a[1] = 0xc0c0a8c1;
				SOUND_DRIVER_GLOBALS->effect_levels_b[0] = 0;
				SOUND_DRIVER_GLOBALS->effect_levels_b[1] = 0xc0c0a8c1;
				((dword *)SOUND_DRIVER_GLOBALS->effect_settings)[0] = 0xc0c0a8c1;
				((dword *)SOUND_DRIVER_GLOBALS->effect_settings)[1] = 0xc0400000;
				((dword *)SOUND_DRIVER_GLOBALS->effect_settings)[2] = 0xc0c0a8c1;
				((dword *)SOUND_DRIVER_GLOBALS->effect_settings)[7] = 0xc0c0a8c1;
				/* the mix bins of the left, right and reverb sends; each gets a plain and a 3D buffer */
				SOUND_DRIVER_GLOBALS->effect_mixbins[0] = 23;
				SOUND_DRIVER_GLOBALS->effect_mixbins[1] = 24;
				SOUND_DRIVER_GLOBALS->effect_mixbins[2] = 25;
				for (long send = 0; send < 3; send++)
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
						if (SUCCEEDED(SOUND_DRIVER_GLOBALS->direct_sound->CreateSoundBuffer(&spatial_description, spatial_buffer, NULL)))
						{
							(*spatial_buffer)->SetMaxDistance(FLT_MAX, DS3D_DEFERRED);
							(*spatial_buffer)->SetMinDistance(FLT_MAX, DS3D_DEFERRED);
							(*spatial_buffer)->Play(0, 0, 0);
						}
					}
				}
				sound_driver_set_effects((c_sound_driver_effects *)&g_sound_driver_effects);
				/* One group of four buffers for each of the two reverbs brings its output to the 3D
				   speaker bins 6 to 9. sound_driver_end_frame sets their volumes. */
				long input_mixbins[8] = {15, 16, 17, 18, 19, 20, 21, 22};
				long output_mixbins[4] = {6, 7, 8, 9};
				for (long group = 0; group < 2; group++)
				{
					for (long i = 0; i < 4; i++)
					{
						LPDIRECTSOUNDBUFFER *buffer = &SOUND_DRIVER_GLOBALS->submix_buffers[group * 4 + i];
						DSBUFFERDESC description;
						memset(&description, 0, sizeof(DSBUFFERDESC));
						description.dwSize = sizeof(description);
						description.dwFlags = DSBCAPS_FXIN2;
						description.dwInputMixBin = input_mixbins[group * 4 + i];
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
				for (long impulse = 0; impulse < 2; impulse++)
				{
					sound_driver_create_impulse_buffer(&SOUND_DRIVER_GLOBALS->impulse_buffers[impulse]);
					SOUND_DRIVER_GLOBALS->impulse_ids[impulse] = NONE;
				}
				SOUND_DRIVER_GLOBALS->volume_a = 1.0f;
				SOUND_DRIVER_GLOBALS->volume_b = 1.0f;
				SOUND_DRIVER_GLOBALS->volume_c = 1.0f;
				SOUND_DRIVER_GLOBALS->volume_d = 1.0f;
				SOUND_DRIVER_GLOBALS->filter_cutoff = 8000;
				SOUND_DRIVER_GLOBALS->filter_gain = 0.0f;
			}
		}
	}
	if (result)
		SOUND_DRIVER_GLOBALS->is_initialized = true;
	else
		sound_driver_dispose();
	return result;
}
