// @flags /O2 /arch:SSE /Gr
/* The voices of the sound driver: their buffers and mix bins, position, volumes, obstruction, occlusion and
   filter. Also the volume fades of the sound classes, which scripts and the game start by the names of the
   classes. */

#include "pool_storage.h"
#include "base_definitions.h"
#include <xtl.h>
#include <string.h>
#include "game_state_memory.h"
#include "crc.h"
#include "globals.h"
#include "sound_mixbins.h"
#include "sound_class_definitions.h"
#include "sound_driver.h"
#include <math.h>

enum
{
	k_sound_class_count = 54,
	k_silence_buffer_size = 1000
};

/* the wave format with natural alignment; the library's own structure is packed */
struct s_wave_format
{
	word format_tag;
	word channels;
	dword samples_per_second;
	dword average_bytes_per_second;
	word block_align;
	word bits_per_sample;
	word extra_size;
};

/* a mix bin table: a count followed by that many pairs */
struct s_mixbin_list
{
	long count;
	DSMIXBINVOLUMEPAIR pairs[8];
};

/* The volumes the game sets. The first four are linear gains from 0 to 1: volume_a is for the direct sound,
   volume_b for its high frequencies and volume_c for what goes to the reverb; volume_d is stored but never
   used. The filter has a cutoff in hertz and a gain in decibels. */
struct s_sound_driver_volumes
{
	real volume_a;
	real volume_b;
	real volume_c;
	real volume_d;
	long filter_cutoff;
	real filter_gain;
};

s_sound_effect_parameters g_sound_driver_effect_parameters =
{
	true, {0, 0, 0},
	0, 0, 0, 0,
	0.0f, 0, 0.0f, 0, 0.25f, 8000, 0.0f
};

#define PIN(n, floor, ceiling) ((n) < (floor) ? (floor) : ((n) > (ceiling) ? (ceiling) : (n)))

/* a gain from 0 to 1 as a volume in hundredths of decibels, from -6400 to 0 */
PRIVATE inline long sound_gain_to_volume(real gain)
{
	long volume;

	if (gain == 0.0f)
	{
		volume = -6400;
	}
	else
	{
		volume = (long)(log10(gain) * 2000.0f);
		if (volume < -6400)
			volume = -6400;
		else if (volume > 0)
			volume = 0;
	}
	return volume;
}

s_sound_class_fade *g_sound_class_fades;
bool g_sound_class_fades_active;

/* the names of the sound classes; the functions that search by name skip the classes without one */
char const *g_sound_driver_category_labels_table[k_sound_class_count] =
{
	"projectile_impact", "projectile_detonation", "projectile_flyby", "",
	"weapon_fire", "weapon_ready", "weapon_reload", "weapon_empty",
	"weapon_charge", "weapon_overheat", "weapon_idle", "weapon_melee",
	"weapon_animation", "object_impacts", "particle_impacts", "",
	"", "", "unit_footsteps", "unit_dialog",
	"unit_animation", "", "vehicle_collision", "vehicle_engine",
	"vehicle_animation", "", "device_door", "",
	"device_machinery", "device_stationary", "", "",
	"music", "ambient_nature", "ambient_machinery", "",
	"huge_ass", "object_looping", "cinematic_music", "",
	"", "", "", "",
	"", "cortana_mission", "cortana_cinematic", "mission_dialog",
	"cinematic_dialog", "scripted_cinematic_foley", "game_event", "ui",
	"test", "multilingual_test"
};

// Creates a looping mono buffer of 1000 silent 8 bit samples, one second long, that plays into mix bin 14 at
// the lowest volume. The numbers 1 and 0 come in as arguments to match the original's code.
PRIVATE __forceinline void sound_driver_create_silent_loop(long one, long zero, LPDIRECTSOUNDBUFFER *buffer_reference)
{
	s_wave_format format;
	DSBUFFERDESC description;
	DSMIXBINVOLUMEPAIR pair;
	DSMIXBINS mixbins;
	long aligned_size;
	byte *memory;
	byte *top;

	memset(&format, 0, 0x12);
	memset(&description, 0, sizeof(description));

	LPDIRECTSOUNDBUFFER buffer = (LPDIRECTSOUNDBUFFER)zero;

	format.format_tag = (word)one;
	format.channels = (word)one;
	format.samples_per_second = k_silence_buffer_size;
	format.average_bytes_per_second = k_silence_buffer_size;
	format.block_align = (word)one;
	format.bits_per_sample = 8;
	format.extra_size = (word)zero;

	description.dwSize = sizeof(description);
	description.dwBufferBytes = (DWORD)zero;
	description.lpwfxFormat = (LPWAVEFORMATEX)&format;
	description.lpMixBins = &mixbins;

	mixbins.dwMixBinCount = (DWORD)one;
	mixbins.lpMixBinVolumePairs = &pair;
	pair.dwMixBin = 0xe;
	pair.lVolume = zero;

	DirectSoundCreateBuffer(&description, &buffer);

	top = (byte *)g_game_state_block.base + g_game_state_block.size;
	memory = (byte *)(((dword)top + 3) & ~3);
	aligned_size = (memory - top) + k_silence_buffer_size;
	g_game_state_block.size += aligned_size;
	crc32_add_bytes(&g_game_state_block.checksum, &aligned_size, sizeof(aligned_size));

	memset(memory, 0, k_silence_buffer_size);
	IDirectSoundBuffer_SetBufferData(buffer, memory, k_silence_buffer_size);
	IDirectSoundBuffer_SetHeadroom(buffer, (DWORD)zero);
	IDirectSoundBuffer_SetVolume(buffer, -10000);
	IDirectSoundBuffer_Play(buffer, (DWORD)zero, (DWORD)zero, (DWORD)one);

	*buffer_reference = buffer;
}

// Creates the buffer of one impulse output. It stays silent until sound_driver_trigger_impulse writes a curve
// into it and turns its volume up.
// @retail 0x221490
void sound_driver_create_impulse_buffer(
	LPDIRECTSOUNDBUFFER *buffer_reference)
{
    sound_driver_create_silent_loop(1, 0, buffer_reference);
}

/* Sends the mix bins to a stream. list holds the bins the stream has now, or is NULL. If it names the same
   bins in the same order, only the volumes are sent, and nothing if they are equal too. The test of a bin
   that appears twice reads values by the position in the list, although it is filled by the number of the
   bin; the original does the same. */
// @retail 0x2215d0
void s_mixbin_settings::set_on_stream(
	s_mixbin_list *list,
	LPDIRECTSOUNDSTREAM stream)
{
	DSMIXBINS out_mixbins;
	DSMIXBINVOLUMEPAIR out_pairs[8];
	long values[32];
	dword changed_mask;
	dword seen_mask;
	bool changed;
	long i;

	out_mixbins.dwMixBinCount = 0;
	out_mixbins.lpMixBinVolumePairs = out_pairs;
	changed_mask = 0;
	seen_mask = 0;

	if (!list)
		goto set_all;
	if (list->count != (long)mixbins.dwMixBinCount)
		goto set_all;
	{
		long count = list->count;
		DSMIXBINVOLUMEPAIR *list_pairs = list->pairs;
		changed = false;

		for (i = 0; i < count; i++)
		{
			long mixbin = pairs[i].dwMixBin;
			dword bit;

			if (list_pairs[i].dwMixBin != (dword)mixbin)
				goto set_all;

			long volume = pairs[i].lVolume;
			if (list_pairs[i].lVolume != volume)
			{
				bit = 1 << mixbin;
				if (seen_mask & bit)
				{
					if (pairs[i].lVolume != values[i])
						goto set_all;
					if (changed_mask & bit)
						goto set_all;
				}
				changed_mask |= bit;
				changed = true;
			}

			bit = 1 << mixbin;
			if (!(seen_mask & bit))
			{
				out_pairs[out_mixbins.dwMixBinCount].lVolume = volume;
				seen_mask |= bit;
				out_pairs[out_mixbins.dwMixBinCount].dwMixBin = mixbin;
				values[mixbin] = volume;
				out_mixbins.dwMixBinCount++;
			}
		}

		if (changed)
			IDirectSoundStream_SetMixBinVolumes(stream, &out_mixbins);
		return;
	}

set_all:
	IDirectSoundStream_SetMixBins(stream, &mixbins);
}

/* The same for a buffer. A difference sets a flag here instead of jumping to the last call, to match the
   original's code. */
// @retail 0x2216f0
void s_mixbin_settings::set_on_buffer(
	s_mixbin_list *list,
	LPDIRECTSOUNDBUFFER buffer)
{
	DSMIXBINS out_mixbins;
	DSMIXBINVOLUMEPAIR out_pairs[8];
	long values[32];
	dword changed_mask;
	dword seen_mask;
	bool changed;
	bool set_all = true;
	long i;

	out_mixbins.dwMixBinCount = 0;
	out_mixbins.lpMixBinVolumePairs = out_pairs;
	changed_mask = 0;
	seen_mask = 0;

	if (list && list->count == (long)mixbins.dwMixBinCount)
	{
		set_all = false;
		long count = list->count;
		DSMIXBINVOLUMEPAIR *list_pairs = list->pairs;
		changed = false;

		for (i = 0; i < count; i++)
		{
			long mixbin = pairs[i].dwMixBin;
			dword bit;

			if (list_pairs[i].dwMixBin != (dword)mixbin)
			{
				set_all = true;
				break;
			}

			long volume = pairs[i].lVolume;
			if (list_pairs[i].lVolume != volume)
			{
				bit = 1 << mixbin;
				if (seen_mask & bit)
				{
					if (pairs[i].lVolume != values[i] || (changed_mask & bit))
					{
						set_all = true;
						break;
					}
				}
				changed_mask |= bit;
				changed = true;
			}

			bit = 1 << mixbin;
			if (!(seen_mask & bit))
			{
				out_pairs[out_mixbins.dwMixBinCount].lVolume = volume;
				seen_mask |= bit;
				out_pairs[out_mixbins.dwMixBinCount].dwMixBin = mixbin;
				values[mixbin] = volume;
				out_mixbins.dwMixBinCount++;
			}
		}
	}

	if (set_all)
		IDirectSoundBuffer_SetMixBins(buffer, &mixbins);
	else if (changed)
		IDirectSoundBuffer_SetMixBinVolumes(buffer, &out_mixbins);
}

// Reserves the fades of all sound classes in the game state and clears them.
// @retail 0x221850
void sound_class_fades_initialize(void)
{
	g_sound_class_fades = (s_sound_class_fade *)game_state_reserve_block("", "", k_sound_class_count * sizeof(s_sound_class_fade));
	memset(g_sound_class_fades, 0, k_sound_class_count * sizeof(s_sound_class_fade));
}

// Starts a new map with every class at full volume, which is zero decibels, and no fade running.
// @retail 0x2218a0
void sound_class_fades_begin_map(void)
{
	long i;

	g_sound_class_fades_active = true;
	for (i = 0; i < k_sound_class_count; i++)
	{
		g_sound_class_fades[i].current = s_decibels(0ul);
		g_sound_class_fades[i].target = s_decibels(0ul);
		g_sound_class_fades[i].time = 0.0f;
	}
}

// Marks the sound class fades inactive when the map ends.
// @retail 0x2218e0
void sound_class_fades_end_map(void)
{
	g_sound_class_fades_active = false;
}

// Clears the pointer to the sound class fade table.
// @retail 0x2218f0
void sound_class_fades_dispose(void)
{
	g_sound_class_fades = NULL;
}

// Moves the level of each class toward its target; delta is the time passed in seconds. One variable holds
// both the fraction of the step and the time left. Written this way to match the original's code.
// @retail 0x221900
void sound_class_fades_update(
	real delta)
{
	long i;

	if (delta > 0.0f)
	{
		for (i = 0; i < k_sound_class_count; i++)
		{
			real time = g_sound_class_fades[i].time;
			real &time_left = time;
			if (time_left > delta)
			{
				s_decibels target = g_sound_class_fades[i].target;
				s_decibels current = g_sound_class_fades[i].current;
				time_left = delta / g_sound_class_fades[i].time;
				g_sound_class_fades[i].current = (target.value - current.value) * time_left + current.value;
				time_left = g_sound_class_fades[i].time - delta;
				g_sound_class_fades[i].time = time_left;
			}
			else
			{
				g_sound_class_fades[i].current = g_sound_class_fades[i].target;
				g_sound_class_fades[i].time = 0.0f;
			}
		}
	}
}

// Fades all sound classes whose names contain the text to a level over a time in seconds, at once for 0. The
// level is in decibels, as the bits of a real, and is limited to -64 to 0. An empty text means every class
// that has a name.
// @retail 0x221980
void __stdcall sound_classes_fade_by_name(
	char const *name,
	long value_bits,
	real time)
{
	char const *search_text = name;
	long i;

	for (i = 0; i < k_sound_class_count; i++)
	{
		if (*g_sound_driver_category_labels_table[i] && strstr(g_sound_driver_category_labels_table[i], search_text))
		{
			s_sound_class_fade *fade = &g_sound_class_fades[i];
			/* The level goes through the storage of name to match the original's code. */
			*(long volatile *)&name = value_bits;
			real value = *(real *)&name;
			dword target;

			if (value < -64.0f)
				target = 0xc2800000;
			else if (value > 0.0f)
				target = 0;
			else
				target = value_bits;

			fade->target = s_decibels(target);
			fade->time = time < 0.0f ? 0.0f : time;
			if (time == 0.0f)
				fade->current = s_decibels(target);
		}
	}
}

// Sets whether sound_class_apply_ducking leaves the class alone.
PRIVATE inline void set_fade_flag(
	s_sound_class_fade &fade,
	bool ignores_ducking)
{
	if (ignores_ducking)
		fade.fade_flag = true;
	else
		fade.fade_flag = false;
}

// Chooses for the sound classes whose names contain the text whether an ambience, such as a playing cutscene,
// makes them quieter.
// @retail 0x221a20
void sound_classes_set_ducking(
	char const *name,
	bool set)
{
	short i;

	for (i = 0; i < k_sound_class_count; ++i)
	{
		if (*g_sound_driver_category_labels_table[i] && strstr(g_sound_driver_category_labels_table[i], name))
			set_fade_flag(g_sound_class_fades[i], !set);
	}
}

/* No code reads this table. */
void (__stdcall *const g_sound_fade_callbacks[])(char const *, long, real) =
{
	sound_classes_fade_by_name
};

// Creates the 3D buffer of a standard voice, into which its stream plays. It goes to the 3D speaker bins 6 to
// 9 and the reverb bin 10. The device's own rolloff and Doppler effect are switched off.
// @retail 0x220a70
bool sound_driver_voice_create_buffer(
	long voice_index)
{
	bool result = false;
	s_sound_driver_voice *voice = &SOUND_DRIVER_GLOBALS->voices[voice_index];
	LPDIRECTSOUND sound_device = SOUND_DRIVER_GLOBALS->direct_sound;
	DSBUFFERDESC description;
	memset(&description, 0, sizeof(description));

	description.dwSize = sizeof(description);
	description.dwFlags = DSBCAPS_CTRL3D | DSBCAPS_MIXIN;
	if (SUCCEEDED(IDirectSound_CreateSoundBuffer(sound_device, &description, &voice->buffer, NULL)))
	{
		DSMIXBINVOLUMEPAIR pairs[5];
		DSMIXBINS mixbins;

		pairs[0].dwMixBin = 6;
		pairs[0].lVolume = 0;
		pairs[1].dwMixBin = 8;
		pairs[1].lVolume = 0;
		pairs[2].dwMixBin = 7;
		pairs[2].lVolume = 0;
		pairs[3].dwMixBin = 9;
		pairs[3].lVolume = 0;
		pairs[4].dwMixBin = 10;
		pairs[4].lVolume = 0;
		mixbins.dwMixBinCount = 5;
		mixbins.lpMixBinVolumePairs = pairs;
		IDirectSoundBuffer_SetMixBins(voice->buffer, &mixbins);
		voice->input_mixbin = 0x1f;
		IDirectSoundBuffer_SetMaxDistance(voice->buffer, FLT_MAX, DS3D_DEFERRED);
		IDirectSoundBuffer_SetMinDistance(voice->buffer, FLT_MAX, DS3D_DEFERRED);
		IDirectSoundBuffer_SetRolloffFactor(voice->buffer, 0.0f, DS3D_DEFERRED);
		IDirectSoundBuffer_SetDopplerFactor(voice->buffer, 0.0f, DS3D_DEFERRED);
		IDirectSoundBuffer_SetConeOutsideVolume(voice->buffer, 0, DS3D_DEFERRED);
		result = true;
	}
	voice->submix = NULL;
	return result;
}

/* Adds a voice after the standard ones: a submix buffer that reads input_mixbin and, if bit 0 of flags is
   set, a 3D buffer that reads it too, which plays at once if bit 1 is set. The result is the index of the
   voice, or NONE if all 64 are taken or the 3D buffer cannot be made. */
// @retail 0x220b90
short sound_driver_voice_new(
	dword flags,
	dword input_mixbin)
{
	short result = NONE;
	s_sound_driver_globals *globals = SOUND_DRIVER_GLOBALS;
	short voice_index = globals->voice_count;

	if (voice_index < 0x40)
	{
		globals->voice_count = voice_index + 1;
		bool three_d = flags & 1;
		bool play = (flags & 2) != 0;
		s_sound_driver_voice &voice = globals->voices[voice_index];
		DSMIXBINVOLUMEPAIR pairs[6];
		DSMIXBINS mixbins;

		{
			DSBUFFERDESC description;
			memset(&description, 0, sizeof(description));

			description.dwSize = sizeof(description);
			description.dwFlags = DSBCAPS_FXIN2;
			description.dwInputMixBin = input_mixbin;
			LPDIRECTSOUND direct_sound = globals->direct_sound;
			if (SUCCEEDED(IDirectSound_CreateSoundBuffer(direct_sound, &description, &voice.submix, NULL)))
			{
				IDirectSoundBuffer_SetVolume(voice.submix, 0);
				pairs[0].dwMixBin = 0;
				pairs[0].lVolume = 0;
				pairs[1].dwMixBin = 1;
				pairs[1].lVolume = 0;
				pairs[2].dwMixBin = 2;
				pairs[2].lVolume = 0;
				pairs[3].dwMixBin = 3;
				pairs[3].lVolume = 0;
				pairs[4].dwMixBin = 4;
				pairs[4].lVolume = 0;
				pairs[5].dwMixBin = 5;
				pairs[5].lVolume = 0;
				mixbins.lpMixBinVolumePairs = pairs;
				mixbins.dwMixBinCount = 6;
				IDirectSoundBuffer_SetMixBins(voice.submix, &mixbins);
				IDirectSoundBuffer_Play(voice.submix, 0, 0, 0);
			}
		}
		result = voice_index;
		if (three_d)
		{
			DSMIXBINVOLUMEPAIR buffer_pairs[5];
			DSBUFFERDESC buffer_description;
			memset(&buffer_description, 0, sizeof(buffer_description));

			buffer_description.dwSize = sizeof(buffer_description);
			buffer_description.dwFlags = (play ? DSBCAPS_FXIN2 : DSBCAPS_FXIN) | DSBCAPS_CTRL3D;
			buffer_description.dwInputMixBin = input_mixbin;
			LPDIRECTSOUND direct_sound = SOUND_DRIVER_GLOBALS->direct_sound;
			if (SUCCEEDED(IDirectSound_CreateSoundBuffer(direct_sound, &buffer_description, &voice.buffer, NULL)))
			{
				buffer_pairs[0].dwMixBin = 6;
				buffer_pairs[0].lVolume = 0;
				buffer_pairs[1].dwMixBin = 8;
				buffer_pairs[1].lVolume = 0;
				buffer_pairs[2].dwMixBin = 7;
				buffer_pairs[2].lVolume = 0;
				buffer_pairs[3].dwMixBin = 9;
				buffer_pairs[3].lVolume = 0;
				buffer_pairs[4].dwMixBin = 10;
				buffer_pairs[4].lVolume = 0;
				mixbins.lpMixBinVolumePairs = buffer_pairs;
				mixbins.dwMixBinCount = 5;
				IDirectSoundBuffer_SetMixBins(voice.buffer, &mixbins);
				voice.input_mixbin = input_mixbin;
				IDirectSoundBuffer_SetMaxDistance(voice.buffer, FLT_MAX, DS3D_DEFERRED);
				IDirectSoundBuffer_SetMinDistance(voice.buffer, FLT_MAX, DS3D_DEFERRED);
				if (play)
					IDirectSoundBuffer_Play(voice.buffer, 0, 0, 0);
			}
			else
			{
				result = NONE;
				SOUND_DRIVER_GLOBALS->voice_count--;
			}
		}
		else
		{
			voice.buffer = NULL;
		}
	}
	return result;
}

// Stores the volumes the game sets, limited to 0 to 1, hands them to the effects processor with the next
// sound_driver_end_frame and marks every voice, so that its next update sends everything.
// @retail 0x220fd0
void sound_driver_set_volumes(
	s_sound_driver_volumes const *volumes)
{
	s_sound_driver_globals *globals;
	long volume;
	long i;

	(globals = SOUND_DRIVER_GLOBALS)->volume_a = PIN(volumes->volume_a, 0.0f, 1.0f);
	globals->volume_b = PIN(volumes->volume_b, 0.0f, 1.0f);
	globals->volume_c = PIN(volumes->volume_c, 0.0f, 1.0f);
	globals->volume_d = PIN(volumes->volume_d, 0.0f, 1.0f);
	globals->filter_cutoff = volumes->filter_cutoff;
	globals->filter_gain = volumes->filter_gain;
	g_sound_driver_effect_parameters.room = sound_gain_to_volume(globals->volume_a);
	g_sound_driver_effect_parameters.room_hf = sound_gain_to_volume(globals->volume_b);
	g_sound_driver_effect_parameters.room_rolloff = 0.0f;
	g_sound_driver_effect_parameters.obstruction_lf_ratio = 0.0f;
	g_sound_driver_effect_parameters.occlusion_lf_ratio = 0.25f;
	volume = sound_gain_to_volume(globals->volume_c);
	volume = PIN(volume, -10000, 0);
	g_sound_driver_effect_parameters.direct = volume;
	g_sound_driver_effect_parameters.direct_hf = volume;
	g_sound_driver_effect_parameters.filter_cutoff = globals->filter_cutoff;
	g_sound_driver_effect_parameters.filter_gain = globals->filter_gain;
	for (i = 0; i < globals->voice_count; i++)
		globals->voices[i].flags &= ~2;
	g_sound_driver_effect_parameters.dirty = true;
}

/* where a level lies between -64 decibels (0) and 0 decibels (1) */
PRIVATE inline real sound_decibels_to_fraction(s_decibels decibels)
{
	return real_inverse_lerp_clamped(-64.0f, 0.0f, decibels.value, true);
}

// Sends the direct and reverb levels, the obstruction, the occlusion and the filter of a voice to its buffer.
// decibels lowers the reverb level. Obstruction and occlusion, from 0 to 1, take away high frequencies.
// @retail 0x2211e0
void sound_driver_voice_environment_set(
	long voice_index,
	s_decibels decibels)
{
	s_sound_driver_globals *globals = SOUND_DRIVER_GLOBALS;
	s_sound_driver_voice *voice = &globals->voices[voice_index];
	DSI3DL2BUFFER parameters;
	DSFILTERDESC filter;
	real attenuation;

	memset(&parameters, 0, sizeof(parameters));

	parameters.lDirect = sound_gain_to_volume(globals->volume_a);
	parameters.lDirectHF = sound_gain_to_volume(globals->volume_b);
	parameters.flRoomRolloffFactor = 0.0f;
	parameters.Obstruction.flLFRatio = 0.0f;
	parameters.Occlusion.flLFRatio = 0.25f;
	attenuation = sound_decibels_to_fraction(decibels);
	long room = sound_gain_to_volume(globals->volume_c) - (long)(6400.0f - attenuation * 6400.0f);
	parameters.lRoom = PIN(room, -10000, 0);
	parameters.lRoomHF = parameters.lRoom;
	parameters.Obstruction.lHFLevel = sound_gain_to_volume(1.0f - voice->obstruction);
	parameters.Occlusion.lHFLevel = sound_gain_to_volume(1.0f - voice->occlusion);
	IDirectSoundBuffer_SetI3DL2Source(voice->buffer, &parameters, DS3D_DEFERRED);
	filter.dwMode = DSFILTER_MODE_DLS2;
	filter.dwQCoefficient = 0;
	filter.adwCoefficients[0] = sound_filter_frequency_coefficient((real)g_sound_driver_effect_parameters.filter_cutoff);
	filter.adwCoefficients[1] = sound_filter_gain_coefficient(g_sound_driver_effect_parameters.filter_gain);
	filter.adwCoefficients[2] = 0;
	filter.adwCoefficients[3] = 0;
	IDirectSoundBuffer_SetFilter(voice->buffer, &filter);
}

/* What the game asks of a voice in each update. Bit 0 of the flags is set while the listener is under water.
   The value in obstruction goes to the occlusion of the voice and the value in occlusion to its obstruction.
   The rates are the largest changes in one update, or 0 for no limit. */
struct s_sound_driver_voice_parameters
{
	byte flags;
	byte unknown01[3];
	point3f position;
	real obstruction;
	real occlusion;
	s_decibels decibels;
	real occlusion_rate;
	real obstruction_rate;
};

/* The flags of a voice, as sound_driver_voice_update writes them. Bit 1, which it sets directly, says that
   the buffer has the position and levels stored in the voice. */
struct s_sound_voice_listener_flags
{
	byte was_submerged : 1;
	byte unknown_1 : 7;
};

/* a change limited to plus or minus a rate */
static __forceinline real sound_voice_limit_occlusion_change(real delta, real rate)
{
	return PIN(delta, -rate, rate);
}

// Moves a voice and brings its obstruction and occlusion to the wanted values, step by step within the rates.
// They jump there at once on the first update, after the volumes have changed or when the listener has gone
// into or out of water. Moves below 0.05 world units and changes below 0.001 are not sent.
// @retail 0x220e00
void sound_driver_voice_update(
	long voice_index,
	s_sound_driver_voice_parameters const *parameters)
{
	s_sound_driver_globals *globals = SOUND_DRIVER_GLOBALS;
	s_sound_driver_voice *voice = &globals->voices[voice_index];
	bool force = !(voice->flags & 2) || !globals->is_initialized;
	byte flag = parameters->flags & 1;
	real occlusion = parameters->obstruction;
	real obstruction = parameters->occlusion;

	if (force ||
		!(fabs(parameters->position.x - voice->position.x) < 0.05f) ||
		!(fabs(parameters->position.y - voice->position.y) < 0.05f) ||
		!(fabs(parameters->position.z - voice->position.z) < 0.05f))
	{
		/* the device's y axis points up, the game's z axis */
		IDirectSoundBuffer_SetPosition(voice->buffer, parameters->position.x, parameters->position.z, parameters->position.y, DS3D_DEFERRED);
		voice->position = parameters->position;
	}
	if (!force && fabs(occlusion - voice->occlusion) < 0.001f &&
		fabs(obstruction - voice->obstruction) < 0.001f &&
		(voice->flags & 1) == flag)
	{
		goto mark_updated;
	}
	if (!force && (voice->flags & 1) == flag && !(0.0f >= parameters->obstruction_rate))
	{
		real rate = parameters->obstruction_rate;
		real *value = &voice->obstruction;
		*value += PIN(obstruction - *value, -rate, rate);
	}
	else
	{
		voice->obstruction = obstruction;
	}
	if (!force && (voice->flags & 1) == flag && !(0.0f >= parameters->occlusion_rate))
	{
		voice->occlusion += sound_voice_limit_occlusion_change(occlusion - voice->occlusion, parameters->occlusion_rate);
	}
	else
	{
		voice->occlusion = occlusion;
	}
	((s_sound_voice_listener_flags *)&voice->flags)->was_submerged = flag;
	sound_driver_voice_environment_set(voice_index, parameters->decibels);
mark_updated:
	voice->flags |= 2;
}
