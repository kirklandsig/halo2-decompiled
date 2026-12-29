// @flags /O2 /arch:SSE /Gr
/* The voices of the sound driver and the volume fades of whole sound classes. A voice is a buffer of the sound
   device, normally a 3D buffer that places sounds around the listener (s_sound_driver_voice). Here are its
   creation, position, volumes, obstruction, occlusion and filter. A mix bin is one of the device's 32 mixing
   buses. s_mixbin_settings sends a stream or buffer its list of bins. The driver's impulse buffers, which
   repeat a short curve, are created here too. Scripts and the game start the fades by sound class name.
   Start at sound_driver_voice_update, at the end, and sound_class_fades_update for the fades. */

#include "static_memory_pool_state.h"
#include "base_definitions.h"
#include <xtl.h>
#include <string.h>
#include <stddef.h>
#include "game_state_memory.h"
#include "crc.h"
#include "sound_mixbins.h"
#include "sound_class_definitions.h"
#include "sound_driver.h"
#include "sound_playback.h"
#include <math.h>
#include "sound_driver_voices_and_fades.h"

enum
{
	k_silent_volume = -6400,	/* -64 decibels, in hundredths */
	k_3d_buffer_mixbin_count = 5,
	k_submix_mixbin_count = 6,
	k_impulse_bits_per_sample = 8,
	k_impulse_alignment_mask = 3
};

#define k_volume_units_per_decade 2000.0f
#define k_occlusion_low_frequency_ratio 0.25f
#define k_voice_position_threshold 0.05f
#define k_voice_attenuation_threshold 0.001f

// The format of a buffer's samples, with the fields of the device's WAVEFORMATEX. That record is packed and this
// one has natural alignment, so only the bytes up to the last field are cleared.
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
	DSMIXBINVOLUMEPAIR pairs[k_maximum_mixbin_pairs];
};

/* The driver stores all four linear gains but applies only the first three.
   The filter has a cutoff in hertz and a gain in decibels. */
struct s_sound_driver_volumes
{
	real direct_gain;
	real direct_hf_gain;
	real reverb_gain;
	real unused_fourth_gain;
	long filter_cutoff;
	real filter_gain;
};

s_sound_effect_parameters g_sound_driver_effect_parameters =
{
	true, {0, 0, 0},
	0, 0, 0, 0,
	0.0f, 0, 0.0f, 0, k_occlusion_low_frequency_ratio, k_default_filter_cutoff_hz, 0.0f
};

/* Converts a linear gain from 0 to 1 to a volume in hundredths of a decibel.
   Limits the result to k_silent_volume through 0. */
PRIVATE inline long sound_gain_to_volume(real gain)
{
	long volume;

	if (gain == 0.0f)
	{
		volume = k_silent_volume;
	}
	else
	{
		volume = (long)(log10(gain) * k_volume_units_per_decade);
		if (volume < k_silent_volume)
			volume = k_silent_volume;
		else if (volume > 0)
			volume = 0;
	}
	return volume;
}

s_sound_class_fade *g_sound_class_fades;	/* one per sound class, in the game state */
bool g_sound_class_fades_active;	/* while a map runs; no code reads it */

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

// Starts a one-second mono loop of zero bytes at minimum volume on the mix bin for impulses. Each sample is
// eight bits. The numbers 1 and 0 come in as arguments to match the original's code.
PRIVATE __forceinline void sound_driver_create_silent_loop(long one, long zero, LPDIRECTSOUNDBUFFER *buffer_reference)
{
	s_wave_format format;
	DSBUFFERDESC description;
	DSMIXBINVOLUMEPAIR pair;
	DSMIXBINS mixbins;
	long aligned_size;
	byte *memory;
	byte *top;

	memset(&format, 0, offsetof(s_wave_format, extra_size) + sizeof(format.extra_size));
	memset(&description, 0, sizeof(description));

	LPDIRECTSOUNDBUFFER buffer = (LPDIRECTSOUNDBUFFER)zero;

	format.format_tag = (word)one;
	format.channels = (word)one;
	format.samples_per_second = k_sound_driver_impulse_buffer_size;
	format.average_bytes_per_second = k_sound_driver_impulse_buffer_size;
	format.block_align = (word)one;
	format.bits_per_sample = k_impulse_bits_per_sample;
	format.extra_size = (word)zero;

	description.dwSize = sizeof(description);
	description.dwBufferBytes = (DWORD)zero;
	description.lpwfxFormat = (LPWAVEFORMATEX)&format;
	description.lpMixBins = &mixbins;

	mixbins.dwMixBinCount = (DWORD)one;
	mixbins.lpMixBinVolumePairs = &pair;
	pair.dwMixBin = _mixbin_impulse;
	pair.lVolume = zero;

	DirectSoundCreateBuffer(&description, &buffer);

	// The static pool includes alignment padding in its allocation checksum.
	top = (byte *)g_static_memory_pool.base + g_static_memory_pool.size;
	memory = (byte *)(((dword)top + k_impulse_alignment_mask) & ~k_impulse_alignment_mask);
	aligned_size = (memory - top) + k_sound_driver_impulse_buffer_size;
	g_static_memory_pool.size += aligned_size;
	crc32_add_bytes(&g_static_memory_pool.checksum, &aligned_size, sizeof(aligned_size));

	memset(memory, 0, k_sound_driver_impulse_buffer_size);
	IDirectSoundBuffer_SetBufferData(buffer, memory, k_sound_driver_impulse_buffer_size);
	IDirectSoundBuffer_SetHeadroom(buffer, (DWORD)zero);
	IDirectSoundBuffer_SetVolume(buffer, k_minimum_volume);
	IDirectSoundBuffer_Play(buffer, (DWORD)zero, (DWORD)zero, (DWORD)one);

	*buffer_reference = buffer;
}

// Creates the buffer of one impulse output. It stays silent until sound_driver_trigger_impulse writes a curve
// into it and turns its volume up.
// @retail 0x221490
void sound_driver_create_impulse_buffer(LPDIRECTSOUNDBUFFER *buffer_reference)
{
	sound_driver_create_silent_loop(1, 0, buffer_reference);
}

/* Sets the mix bins and volumes of a stream. If the bins match the current list in order, it normally
   sends only volumes, and nothing if those match too. Stereo can put the same bin in the list twice.
   A changed duplicate can force a full update. */
// @retail 0x2215d0
void s_mixbin_settings::set_on_stream(
	s_mixbin_list *list,
	LPDIRECTSOUNDSTREAM stream)
{
	DSMIXBINS out_mixbins;
	DSMIXBINVOLUMEPAIR out_pairs[k_maximum_mixbin_pairs];
	long first_volume[k_mixbin_count];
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

		// Check for routing changes or duplicate bins that need a full update.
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
					// Stored by bin and read by list position, first_volume[i] can be unset, as in the original.
					if (pairs[i].lVolume != first_volume[i])
						goto set_all;
					if (changed_mask & bit)
						goto set_all;
				}
				changed_mask |= bit;
				changed = true;
			}

			// Send each bin only once in a volume update.
			bit = 1 << mixbin;
			if (!(seen_mask & bit))
			{
				out_pairs[out_mixbins.dwMixBinCount].lVolume = volume;
				seen_mask |= bit;
				out_pairs[out_mixbins.dwMixBinCount].dwMixBin = mixbin;
				first_volume[mixbin] = volume;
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

/* Sets the mix bins and volumes of a buffer with the same checks as set_on_stream.
   The loop sets the set_all flag instead of jumping to the final call, to match the original's code. */
// @retail 0x2216f0
void s_mixbin_settings::set_on_buffer(
	s_mixbin_list *list,
	LPDIRECTSOUNDBUFFER buffer)
{
	DSMIXBINS out_mixbins;
	DSMIXBINVOLUMEPAIR out_pairs[k_maximum_mixbin_pairs];
	long first_volume[k_mixbin_count];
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

		// Check for routing changes or duplicate bins that need a full update.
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
					// Stored by bin and read by list position, first_volume[i] can be unset, as in the original.
					if (pairs[i].lVolume != first_volume[i] || (changed_mask & bit))
					{
						set_all = true;
						break;
					}
				}
				changed_mask |= bit;
				changed = true;
			}

			// Send each bin only once in a volume update.
			bit = 1 << mixbin;
			if (!(seen_mask & bit))
			{
				out_pairs[out_mixbins.dwMixBinCount].lVolume = volume;
				seen_mask |= bit;
				out_pairs[out_mixbins.dwMixBinCount].dwMixBin = mixbin;
				first_volume[mixbin] = volume;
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
	g_sound_class_fades = (s_sound_class_fade *)
		game_state_reserve_block("", "", k_sound_class_count * sizeof(s_sound_class_fade));
	memset(g_sound_class_fades, 0, k_sound_class_count * sizeof(s_sound_class_fade));
}

// Activates the class fades for a new map and resets every class to full volume, or zero decibels.
// No fade is running. Each class keeps its setting for whether a cutscene can lower its volume.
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

// Marks the fades as inactive when a map ends. Their levels stay.
// @retail 0x2218e0
void sound_class_fades_end_map(void)
{
	g_sound_class_fades_active = false;
}

// Forgets the fades. Their storage belongs to the game state.
// @retail 0x2218f0
void sound_class_fades_dispose(void)
{
	g_sound_class_fades = NULL;
}

// Moves the volume of each class toward its target, in even steps of decibels. For a partial step, time_left
// temporarily holds the fraction of the remaining fade covered by delta, then the seconds still to go.
// @retail 0x221900
void sound_class_fades_update(real delta)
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

// Fades named classes containing the search text. Empty text matches every named class. The target
// is a real passed as bits and clamped to -64 through 0 decibels. Zero seconds applies it immediately.
// Negative times are stored as zero but leave the current level alone until the next positive update.
// @retail 0x221980
void __stdcall sound_classes_fade_by_name(
	char const *name,
	long target_bits,
	real time)
{
	char const *search_text = name;
	long i;

	for (i = 0; i < k_sound_class_count; i++)
	{
		if (*g_sound_driver_category_labels_table[i] &&
			strstr(g_sound_driver_category_labels_table[i], search_text))
		{
			s_sound_class_fade *fade = &g_sound_class_fades[i];
			/* The target level's bits are stored in name to match the original's code.
			   search_text still holds the string for later classes. */
			*(long volatile *)&name = target_bits;
			real target_db = *(real *)&name;
			dword target;

			if (target_db < k_sound_silence_db)
				target = k_sound_silence_bits;
			else if (target_db > 0.0f)
				target = 0;
			else
				target = target_bits;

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
		fade.ignores_ducking = true;
	else
		fade.ignores_ducking = false;
}

// Chooses for the sound classes whose names contain the text whether an ambience, such as a playing cutscene,
// makes them quieter.
// @retail 0x221a20
void sound_classes_set_ducking(
	char const *name,
	bool enable_ducking)
{
	short i;

	for (i = 0; i < k_sound_class_count; ++i)
	{
		if (*g_sound_driver_category_labels_table[i] && strstr(g_sound_driver_category_labels_table[i], name))
			set_fade_flag(g_sound_class_fades[i], !enable_ducking);
	}
}

/* No code reads this table. */
void (__stdcall *const g_sound_fade_callbacks[])(char const *, long, real) =
{
	sound_classes_fade_by_name
};

// Creates a standard voice's 3D buffer and returns true if the device creates it successfully.
// The stream plays into this buffer, which feeds the speakers and the reverb.
// The game computes how distance lowers the volume and how motion changes the pitch.
// The driver switches off both device effects, called rolloff and Doppler.
// @retail 0x220a70
bool sound_driver_voice_create_buffer(long voice_index)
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
		DSMIXBINVOLUMEPAIR pairs[k_3d_buffer_mixbin_count];
		DSMIXBINS mixbins;

		pairs[0].dwMixBin = _mixbin_front_left;
		pairs[0].lVolume = 0;
		pairs[1].dwMixBin = _mixbin_rear_left;
		pairs[1].lVolume = 0;
		pairs[2].dwMixBin = _mixbin_front_right;
		pairs[2].lVolume = 0;
		pairs[3].dwMixBin = _mixbin_rear_right;
		pairs[3].lVolume = 0;
		pairs[4].dwMixBin = _mixbin_reverb;
		pairs[4].lVolume = 0;
		mixbins.dwMixBinCount = k_3d_buffer_mixbin_count;
		mixbins.lpMixBinVolumePairs = pairs;
		IDirectSoundBuffer_SetMixBins(voice->buffer, &mixbins);
		voice->input_mixbin = _mixbin_positional;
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

enum e_sound_driver_new_voice_flag
{
	_sound_driver_new_voice_3d_flag = 0x1,	/* with a 3D buffer on the same bin */
	_sound_driver_new_voice_plays_flag = 0x2	/* that buffer starts at once */
};

/* Adds a voice after the standard voices and returns its index. Its submix is a buffer that plays
   whatever arrives on input_mixbin through the six direct speaker bins. An optional 3D buffer
   takes the same input and places it around the listener.
   Returns NONE if all slots are taken or the requested 3D buffer fails. A failed submix alone
   still consumes a slot. A failed 3D buffer leaves any submix playing. */
// @retail 0x220b90
short sound_driver_voice_new(
	dword flags,
	dword input_mixbin)
{
	short result = NONE;
	s_sound_driver_globals *globals = SOUND_DRIVER_GLOBALS;
	short voice_index = globals->voice_count;

	// Reserve a voice before creating either buffer. Only failure of the 3D buffer releases it.
	if (voice_index < k_sound_driver_voice_count)
	{
		globals->voice_count = voice_index + 1;
		bool create_3d_buffer = flags & _sound_driver_new_voice_3d_flag;
		bool start_3d_buffer = (flags & _sound_driver_new_voice_plays_flag) != 0;
		s_sound_driver_voice &voice = globals->voices[voice_index];

		// Route the input bin to the six direct speaker bins.
		DSMIXBINVOLUMEPAIR pairs[k_submix_mixbin_count];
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
				pairs[0].dwMixBin = _mixbin_direct_front_left;
				pairs[0].lVolume = 0;
				pairs[1].dwMixBin = _mixbin_direct_front_right;
				pairs[1].lVolume = 0;
				pairs[2].dwMixBin = _mixbin_center;
				pairs[2].lVolume = 0;
				pairs[3].dwMixBin = _mixbin_low_frequency;
				pairs[3].lVolume = 0;
				pairs[4].dwMixBin = _mixbin_direct_rear_left;
				pairs[4].lVolume = 0;
				pairs[5].dwMixBin = _mixbin_direct_rear_right;
				pairs[5].lVolume = 0;
				mixbins.lpMixBinVolumePairs = pairs;
				mixbins.dwMixBinCount = k_submix_mixbin_count;
				IDirectSoundBuffer_SetMixBins(voice.submix, &mixbins);
				IDirectSoundBuffer_Play(voice.submix, 0, 0, 0);
			}
		}
		result = voice_index;

		// The optional 3D buffer places the same input in the world and feeds the reverb.
		if (create_3d_buffer)
		{
			DSMIXBINVOLUMEPAIR buffer_pairs[k_3d_buffer_mixbin_count];
			DSBUFFERDESC buffer_description;
			memset(&buffer_description, 0, sizeof(buffer_description));

			buffer_description.dwSize = sizeof(buffer_description);
			buffer_description.dwFlags = (start_3d_buffer ? DSBCAPS_FXIN2 : DSBCAPS_FXIN) | DSBCAPS_CTRL3D;
			buffer_description.dwInputMixBin = input_mixbin;
			LPDIRECTSOUND direct_sound = SOUND_DRIVER_GLOBALS->direct_sound;
			if (SUCCEEDED(IDirectSound_CreateSoundBuffer(direct_sound, &buffer_description, &voice.buffer, NULL)))
			{
				buffer_pairs[0].dwMixBin = _mixbin_front_left;
				buffer_pairs[0].lVolume = 0;
				buffer_pairs[1].dwMixBin = _mixbin_rear_left;
				buffer_pairs[1].lVolume = 0;
				buffer_pairs[2].dwMixBin = _mixbin_front_right;
				buffer_pairs[2].lVolume = 0;
				buffer_pairs[3].dwMixBin = _mixbin_rear_right;
				buffer_pairs[3].lVolume = 0;
				buffer_pairs[4].dwMixBin = _mixbin_reverb;
				buffer_pairs[4].lVolume = 0;
				mixbins.lpMixBinVolumePairs = buffer_pairs;
				mixbins.dwMixBinCount = k_3d_buffer_mixbin_count;
				IDirectSoundBuffer_SetMixBins(voice.buffer, &mixbins);
				voice.input_mixbin = input_mixbin;
				IDirectSoundBuffer_SetMaxDistance(voice.buffer, FLT_MAX, DS3D_DEFERRED);
				IDirectSoundBuffer_SetMinDistance(voice.buffer, FLT_MAX, DS3D_DEFERRED);
				if (start_3d_buffer)
					IDirectSoundBuffer_Play(voice.buffer, 0, 0, 0);
			}
			else
			{
				result = NONE;
				// Release the reserved voice.
				// The driver pointer is read again after the device call to match the original's code.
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

// Stores the game's volume and filter settings and marks every voice for a full update.
// The effect sends are the left, right and reverb buffers that sounds share (sound_effect_sends.h). At
// sound_driver_end_frame the reverb send takes the direct, high frequency and reverb gains, and the left and
// right sends take the filter settings.
// @retail 0x220fd0
void sound_driver_set_volumes(s_sound_driver_volumes const *volumes)
{
	s_sound_driver_globals *globals;
	long volume;
	long i;

	(globals = SOUND_DRIVER_GLOBALS)->direct_gain = CLAMP_TO_RANGE(volumes->direct_gain, 0.0f, 1.0f);
	globals->direct_hf_gain = CLAMP_TO_RANGE(volumes->direct_hf_gain, 0.0f, 1.0f);
	globals->reverb_gain = CLAMP_TO_RANGE(volumes->reverb_gain, 0.0f, 1.0f);
	globals->unused_fourth_gain = CLAMP_TO_RANGE(volumes->unused_fourth_gain, 0.0f, 1.0f);
	globals->filter_cutoff = volumes->filter_cutoff;
	globals->filter_gain = volumes->filter_gain;

	// Effect sends take device volumes in hundredths of a decibel.
	g_sound_driver_effect_parameters.direct = sound_gain_to_volume(globals->direct_gain);
	g_sound_driver_effect_parameters.direct_hf = sound_gain_to_volume(globals->direct_hf_gain);
	g_sound_driver_effect_parameters.room_rolloff = 0.0f;
	g_sound_driver_effect_parameters.obstruction_lf_ratio = 0.0f;
	g_sound_driver_effect_parameters.occlusion_lf_ratio = k_occlusion_low_frequency_ratio;
	volume = sound_gain_to_volume(globals->reverb_gain);
	volume = CLAMP_TO_RANGE(volume, k_minimum_volume, 0);
	g_sound_driver_effect_parameters.room = volume;
	g_sound_driver_effect_parameters.room_hf = volume;
	g_sound_driver_effect_parameters.filter_cutoff = globals->filter_cutoff;
	g_sound_driver_effect_parameters.filter_gain = globals->filter_gain;

	// Force every voice to pick up the new mix on its next update.
	for (i = 0; i < globals->voice_count; i++)
		globals->voices[i].flags &= ~_sound_driver_voice_valid_flag;
	g_sound_driver_effect_parameters.dirty = true;
}

/* Returns the fraction of the range from -64 to 0 decibels that the level covers.
   Levels at or below -64 give 0. Levels at or above 0 give 1. */
PRIVATE inline real sound_decibels_to_fraction(s_decibels decibels)
{
	return real_inverse_lerp_clamped(k_sound_silence_db, 0.0f, decibels.value, true);
}

// Sends the direct and reverb levels, the obstruction, the occlusion and the filter of a voice to its buffer.
// Obstruction measures how much of the sound path is blocked. Occlusion measures the loss through doors.
// Both run from 0 to 1 and reduce high frequencies. reverb_gain, in decibels, lowers the reverb level.
// @retail 0x2211e0
void sound_driver_voice_environment_set(
	long voice_index,
	s_decibels reverb_gain)
{
	s_sound_driver_globals *globals = SOUND_DRIVER_GLOBALS;
	s_sound_driver_voice *voice = &globals->voices[voice_index];
	DSI3DL2BUFFER parameters;
	DSFILTERDESC filter;
	real reverb_level_fraction;

	memset(&parameters, 0, sizeof(parameters));

	parameters.lDirect = sound_gain_to_volume(globals->direct_gain);
	parameters.lDirectHF = sound_gain_to_volume(globals->direct_hf_gain);
	parameters.flRoomRolloffFactor = 0.0f;
	parameters.Obstruction.flLFRatio = 0.0f;
	parameters.Occlusion.flLFRatio = k_occlusion_low_frequency_ratio;
	reverb_level_fraction = sound_decibels_to_fraction(reverb_gain);
	long room = sound_gain_to_volume(globals->reverb_gain) -
		(long)(k_sound_volume_range - reverb_level_fraction * k_sound_volume_range);
	parameters.lRoom = CLAMP_TO_RANGE(room, k_minimum_volume, 0);
	parameters.lRoomHF = parameters.lRoom;
	parameters.Obstruction.lHFLevel = sound_gain_to_volume(1.0f - voice->obstruction);
	parameters.Occlusion.lHFLevel = sound_gain_to_volume(1.0f - voice->occlusion);
	IDirectSoundBuffer_SetI3DL2Source(voice->buffer, &parameters, DS3D_DEFERRED);

	// Use the same filter as the effect sends.
	filter.dwMode = DSFILTER_MODE_DLS2;
	filter.dwQCoefficient = 0;
	filter.adwCoefficients[0] = sound_filter_frequency_coefficient((real)g_sound_driver_effect_parameters.filter_cutoff);
	filter.adwCoefficients[1] = sound_filter_gain_coefficient(g_sound_driver_effect_parameters.filter_gain);
	filter.adwCoefficients[2] = 0;
	filter.adwCoefficients[3] = 0;
	IDirectSoundBuffer_SetFilter(voice->buffer, &filter);
}

// Where a voice is and what muffles it. Playback scales each rate by elapsed time. Its view in sound_playback.cpp
// writes reverb_gain as a real. The driver reads the same bits as s_decibels and uses the gain to lower
// the room level it sends to the buffer.
struct s_sound_driver_voice_parameters
{
	byte flags;	/* e_sound_driver_voice_flag */
	byte unknown01[3];
	point3f position;
	real occlusion;
	real obstruction;
	s_decibels reverb_gain;
	real occlusion_rate;
	real obstruction_rate;
};

// Write only the listener bit, preserving the other flags in the same byte.
struct s_sound_voice_listener_flags
{
	byte was_submerged : 1;
	byte unknown_1 : 7;
};

// Limits a change in occlusion to rate, the largest change allowed in this frame. The occlusion clamp is inlined to
// match the original's code.
static __forceinline real sound_voice_limit_occlusion_change(real delta, real rate)
{
	return CLAMP_TO_RANGE(delta, -rate, rate);
}

// Sends a voice's position, obstruction and occlusion to the device where they have changed enough.
// Normally a move of 0.05 world units on any axis updates position. A change of 0.001 or more in either
// obstruction or occlusion updates both within their rates. A change in reverb gain alone does nothing.
// An update is forced while the voice's valid flag is clear, as for a newly placed voice or after
// sound_driver_set_volumes, and while the driver is not initialized yet. It sends the position too.
// Forced updates and changes in the submerged flag (whether the listener is inside its cluster's fog zone) bypass
// the rates and refresh the environment.
// @retail 0x220e00
void sound_driver_voice_update(
	long voice_index,
	s_sound_driver_voice_parameters const *parameters)
{
	s_sound_driver_globals *globals = SOUND_DRIVER_GLOBALS;
	s_sound_driver_voice *voice = &globals->voices[voice_index];
	bool force = !(voice->flags & _sound_driver_voice_valid_flag) || !globals->is_initialized;
	byte submerged = parameters->flags & _sound_driver_voice_submerged_flag;
	real occlusion = parameters->occlusion;
	real obstruction = parameters->obstruction;

	// Position changes are independent of the environment update below.
	if (force ||
		!(fabs(parameters->position.x - voice->position.x) < k_voice_position_threshold) ||
		!(fabs(parameters->position.y - voice->position.y) < k_voice_position_threshold) ||
		!(fabs(parameters->position.z - voice->position.z) < k_voice_position_threshold))
	{
		// The device uses Y for height. The game uses Z.
		IDirectSoundBuffer_SetPosition(voice->buffer,
			parameters->position.x, parameters->position.z, parameters->position.y, DS3D_DEFERRED);
		voice->position = parameters->position;
	}

	// Small changes accumulate against the last levels sent to the device.
	if (!force && fabs(occlusion - voice->occlusion) < k_voice_attenuation_threshold &&
		fabs(obstruction - voice->obstruction) < k_voice_attenuation_threshold &&
		(voice->flags & _sound_driver_voice_submerged_flag) == submerged)
	{
		goto mark_updated;
	}

	// Each positive rate limits one level. A zero or negative rate takes the new level at once.
	if (!force && (voice->flags & _sound_driver_voice_submerged_flag) == submerged &&
		!(0.0f >= parameters->obstruction_rate))
	{
		real rate = parameters->obstruction_rate;
		real *current_obstruction = &voice->obstruction;
		*current_obstruction += CLAMP_TO_RANGE(obstruction - *current_obstruction, -rate, rate);
	}
	else
	{
		voice->obstruction = obstruction;
	}
	if (!force && (voice->flags & _sound_driver_voice_submerged_flag) == submerged &&
		!(0.0f >= parameters->occlusion_rate))
	{
		voice->occlusion += sound_voice_limit_occlusion_change(occlusion - voice->occlusion, parameters->occlusion_rate);
	}
	else
	{
		voice->occlusion = occlusion;
	}
	((s_sound_voice_listener_flags *)&voice->flags)->was_submerged = submerged;
	sound_driver_voice_environment_set(voice_index, parameters->reverb_gain);
mark_updated:
	voice->flags |= _sound_driver_voice_valid_flag;
}
