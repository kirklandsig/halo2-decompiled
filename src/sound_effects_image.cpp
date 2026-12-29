// @flags /O2 /Gr
/* Loads the effects image, the program of the sound processor, and maps named effects to mix bins (the
   device's 32 mixing buses) and processor effects. Restores the saved speaker settings when sounds stop using them.
   At startup the sound driver calls sound_effects_load_image and later sound_effects_create_input_voices. At the end
   of every frame it calls sound_effects_restore_unused. */

#include "base_definitions.h"
#include <xtl.h>
#include <string.h>
#include "crc.h"
#include "sound_driver.h"
#include "network_voice.h"
#include "static_memory_pool_state.h"
#include "sound_effects_image.h"
#include "sound_mixbins.h"
#include "sound_speaker_gains.h"
#include "layout_checks.h"

/* the sound driver (sound_driver_voices_and_fades.cpp) */
short sound_driver_voice_new(dword flags, dword input_mixbin);

enum
{
	k_front_speaker_effects_mask = (1 << _image_effect_front_left) | (1 << _image_effect_front_right),
	k_rear_speaker_effects_mask = (1 << _image_effect_rear_left) | (1 << _image_effect_rear_right),
	k_speaker_settings_offset = 0x20,	/* bytes from the start of a speaker effect's state to its settings */
	k_effect_state_input_count = 10,
	k_effect_voice_input = 1,
	k_mixbin_address_shift = 5,	/* 32 words per bin */
	/* The address of a mix bin lies in one of these two ranges, each with room for 32 bins. */
	k_first_mixbin_address = 0xc00,
	k_last_mixbin_address = 0xfe0,
	k_first_alt_mixbin_address = 0x1400,
	k_last_alt_mixbin_address = 0x17e0,
	k_effect_storage_alignment_mask = 3
};

/* The other three effects of the voice engine. */
enum
{
	_second_voice_image_effect = k_first_voice_image_effect + 1,
	_third_voice_image_effect,
	_fourth_voice_image_effect
};

/* The mix bins of the components that have one of their own. */
enum
{
	_mixbin_extra_voice_component = 13,
	_mixbin_27 = 27,
	_mixbin_28 = 28,
	_mixbin_29 = 29,
	_mixbin_30 = 30
};

/* Where to find an input mix bin: the effect index and the slot in its input_mixbins array. */
struct s_effect_mixbin
{
	long effect;
	long input_index;
};

// The inputs that sound_effects_create_input_voices looks at. Only _image_effect_extra_voice gets a voice. The second
// input of all four voice engine effects is looked up too, without use.
const s_effect_mixbin g_sound_effect_input_mixbin_table[] =
{
	{ _image_effect_extra_voice, k_effect_voice_input },
	{ k_first_voice_image_effect, k_effect_voice_input },
	{ _second_voice_image_effect, k_effect_voice_input },
	{ _third_voice_image_effect, k_effect_voice_input },
	{ _fourth_voice_image_effect, k_effect_voice_input },
};

/* the start of an effect's state, as the sound device returns it: its memory, then the addresses of its
   input mix bins */
struct s_effect_state
{
	DWORD scratch_offset;
	DWORD scratch_length;
	DWORD y_memory_offset;
	DWORD y_memory_length;
	DWORD flags;
	DWORD input_mixbins[k_effect_state_input_count];
};
CHECK_SIZE(s_effect_state, 0x3c);

/* The number of the mix bin at an address, or NONE if it is not in the given range. The buffer of a bin has
   32 words. */
static inline long mixbin_from_address(dword address, dword first, dword last)
{
	long result = NONE;
	dword pinned;

	if (address < first)
		pinned = first;
	else if (address > last)
		pinned = last;
	else
		pinned = address;
	if (pinned == address)
		result = (address - first) >> k_mixbin_address_shift;

	return result;
}

// Adds a driver voice that reads the input mix bin of _image_effect_extra_voice.
// The other effects in the table get none. The function discards the returned voice index and leaves the
// effect's entry in s_voice_effects::buffer_indices (its requested buffer) at NONE. So
// sound_effect_set_request_routing requests no buffer for it.
// The input addresses are valid only for the expected effects image.
// @retail 0x191420
void sound_effects_create_input_voices(LPDIRECTSOUND direct_sound)
{
	if (g_sound_effects_image->description->dwEffectCount == k_image_effect_count)
	{
		for (long i = 0; i < NUMBEROF(g_sound_effect_input_mixbin_table); i++)
		{
			s_effect_state state;
			dword address;
			long mixbin;

			IDirectSound_GetEffectData(direct_sound, g_sound_effect_input_mixbin_table[i].effect, 0, &state, sizeof(state));
			address = state.input_mixbins[g_sound_effect_input_mixbin_table[i].input_index];
			mixbin = mixbin_from_address(address, k_first_mixbin_address, k_last_mixbin_address);
			if (mixbin == NONE)
				mixbin = mixbin_from_address(address, k_first_alt_mixbin_address, k_last_alt_mixbin_address);
			if ((1 << g_sound_effect_input_mixbin_table[i].effect) & (1 << _image_effect_extra_voice) && mixbin != NONE)
				sound_driver_voice_new(0, mixbin);
		}
	}
}

// Gets the mix bin that an effect component of the given name plays into, or NONE.
// @retail 0x1914f0
long sound_effect_get_mixbin(long string_handle)
{
	long result = NONE;

	switch (string_handle)
	{
	case _sound_effect_component_extra_voice:
		result = _mixbin_extra_voice_component;
		break;
	case _sound_effect_component_impulse:
		result = _mixbin_impulse;
		break;
	case _sound_effect_component_mixbin_27:
		result = _mixbin_27;
		break;
	case _sound_effect_component_mixbin_28:
		result = _mixbin_28;
		break;
	case _sound_effect_component_mixbin_29:
		result = _mixbin_29;
		break;
	case _sound_effect_component_mixbin_30:
		result = _mixbin_30;
		break;
	}

	return result;
}

// Gets the mask of the processor effects that a named sound effect uses, bit n for effect n. NONE selects the whole
// component. Only _sound_effect_component_speakers accepts a single speaker (e_sound_speaker, excluding the center).
// @retail 0x191660
dword sound_effect_get_dsp_mask(long string_handle, long speaker_index)
{
	dword result = 0;

	if (speaker_index == NONE)
	{
		if (string_handle != _sound_effect_component_speakers)
		{
			if (string_handle != _sound_effect_component_rear_speakers)
			{
				if (string_handle != _sound_effect_component_front_speakers)
				{
					if (string_handle == _sound_effect_component_extra_voice)
						result = 1 << _image_effect_extra_voice;
				}
				else
					result = k_front_speaker_effects_mask;
			}
			else
				result = k_rear_speaker_effects_mask;
		}
		else
			result = k_front_speaker_effects_mask | k_rear_speaker_effects_mask;
	}
	else if (string_handle == _sound_effect_component_speakers)
	{
		switch (speaker_index)
		{
		case _sound_speaker_front_left:
			result = 1 << _image_effect_front_left;
			break;
		case _sound_speaker_front_right:
			result = 1 << _image_effect_front_right;
			break;
		case _sound_speaker_rear_left:
			result = 1 << _image_effect_rear_left;
			break;
		case _sound_speaker_rear_right:
			result = 1 << _image_effect_rear_right;
			break;
		}
	}

	return result;
}

s_voice_effects *g_sound_effects_image;

// Puts the saved settings back into the four speaker effects and marks none of them as in use. The
// original tests the image for NULL only after it has used it.
// @retail 0x191270
void sound_effects_restore_defaults(void)
{
	LPDIRECTSOUND direct_sound = SOUND_DRIVER_GLOBALS->direct_sound;

	IDirectSound_SetEffectData(direct_sound, _image_effect_front_left, k_speaker_settings_offset,
		g_sound_effects_image->speaker_settings[_sound_speaker_front_left],
		sizeof(g_sound_effects_image->speaker_settings[0]), DSFX_IMMEDIATE);
	IDirectSound_SetEffectData(direct_sound, _image_effect_front_right, k_speaker_settings_offset,
		g_sound_effects_image->speaker_settings[_sound_speaker_front_right],
		sizeof(g_sound_effects_image->speaker_settings[0]), DSFX_IMMEDIATE);
	IDirectSound_SetEffectData(direct_sound, _image_effect_rear_left, k_speaker_settings_offset,
		g_sound_effects_image->speaker_settings[_sound_speaker_rear_left],
		sizeof(g_sound_effects_image->speaker_settings[0]), DSFX_IMMEDIATE);
	IDirectSound_SetEffectData(direct_sound, _image_effect_rear_right, k_speaker_settings_offset,
		g_sound_effects_image->speaker_settings[_sound_speaker_rear_right],
		sizeof(g_sound_effects_image->speaker_settings[0]), DSFX_IMMEDIATE);
	if (g_sound_effects_image)
	{
		g_sound_effects_image->used_last_frame = 0;
		g_sound_effects_image->used_this_frame = 0;
	}
}

// Restores the saved settings of speaker effects used last frame and unused this frame.
// Runs at the end of the frame. sound_driver_apply_effect_blocks marks an effect as used even when
// its settings already match.
// @retail 0x191550
void sound_effects_restore_unused(void)
{
	dword restore_mask = g_sound_effects_image->used_last_frame & ~g_sound_effects_image->used_this_frame;
	LPDIRECTSOUND direct_sound = SOUND_DRIVER_GLOBALS->direct_sound;

	if (restore_mask & (1 << _image_effect_front_left))
		IDirectSound_SetEffectData(direct_sound, _image_effect_front_left, k_speaker_settings_offset,
			g_sound_effects_image->speaker_settings[_sound_speaker_front_left],
			sizeof(g_sound_effects_image->speaker_settings[0]), DSFX_IMMEDIATE);
	if (restore_mask & (1 << _image_effect_front_right))
		IDirectSound_SetEffectData(direct_sound, _image_effect_front_right, k_speaker_settings_offset,
			g_sound_effects_image->speaker_settings[_sound_speaker_front_right],
			sizeof(g_sound_effects_image->speaker_settings[0]), DSFX_IMMEDIATE);
	if (restore_mask & (1 << _image_effect_rear_left))
		IDirectSound_SetEffectData(direct_sound, _image_effect_rear_left, k_speaker_settings_offset,
			g_sound_effects_image->speaker_settings[_sound_speaker_rear_left],
			sizeof(g_sound_effects_image->speaker_settings[0]), DSFX_IMMEDIATE);
	if (restore_mask & (1 << _image_effect_rear_right))
		IDirectSound_SetEffectData(direct_sound, _image_effect_rear_right, k_speaker_settings_offset,
			g_sound_effects_image->speaker_settings[_sound_speaker_rear_right],
			sizeof(g_sound_effects_image->speaker_settings[0]), DSFX_IMMEDIATE);

	g_sound_effects_image->used_last_frame = g_sound_effects_image->used_this_frame;
	g_sound_effects_image->used_this_frame = 0;
}

/* Loads the effects image into the sound processor again, after a reset of the processor or from a script.
   If the voice chat globals (g_voice_globals) and the voice engine (g_voice_xhv) are both initialized, it shuts
   down the engine before the download.
   It calls voice_start_engine after every download attempt. */
// @retail 0x1915f0
void sound_effects_reload_image(void)
{
	if (XLoadSection("DSPImage"))
	{
		DSEFFECTIMAGELOC location;

		location.dwI3DL2ReverbIndex = _image_effect_first_reverb;
		location.dwCrosstalkIndex = _image_effect_crosstalk;
		if (g_voice_globals.initialized && g_voice_xhv.initialized)
		{
			voice_xhv_dispose(&g_voice_xhv);
			g_voice_globals.voice_enabled_mask = 0;
		}
		XAudioDownloadEffectsImage("DSPImage", &location, XAUDIO_DOWNLOADFX_XBESECTION, &g_sound_effects_image->description);
		voice_start_engine();
		XFreeSection("DSPImage");
	}
}

// Loads the effects image into the sound processor and returns true if the download succeeds.
// On success, saves the settings of the four speaker effects. The static memory pool includes
// the allocation size, with its padding, in its checksum. A failed download returns false
// but keeps the allocation.
// @retail 0x191300
bool sound_effects_load_image(LPDIRECTSOUND direct_sound)
{
	bool result = false;

	if (XLoadSection("DSPImage"))
	{
		byte *block_end = (byte *)(g_static_memory_pool.size + g_static_memory_pool.base);
		s_voice_effects *effects = (s_voice_effects *)
			(((dword)block_end + k_effect_storage_alignment_mask) & ~k_effect_storage_alignment_mask);
		long aligned_size = ((byte *)effects - block_end) + sizeof(s_voice_effects);
		DSEFFECTIMAGELOC location;

		g_static_memory_pool.size += aligned_size;
		crc32_add_bytes(&g_static_memory_pool.checksum, &aligned_size, sizeof(aligned_size));
		// Each effect starts with NONE for its requested buffer.
		memset(effects->buffer_indices, 0xff, sizeof(effects->buffer_indices));
		// Keep the signed 16-bit store to the current mask for the original compiler.
		short *used_this_frame = (short *)&effects->used_this_frame;
		*used_this_frame = 0;
		effects->used_last_frame = 0;
		g_sound_effects_image = effects;
		location.dwI3DL2ReverbIndex = _image_effect_first_reverb;
		location.dwCrosstalkIndex = _image_effect_crosstalk;
		if (SUCCEEDED(XAudioDownloadEffectsImage("DSPImage", &location, XAUDIO_DOWNLOADFX_XBESECTION, &effects->description)))
			result = true;
		XFreeSection("DSPImage");

		if (result)
		{
			IDirectSound_GetEffectData(direct_sound, _image_effect_front_left, k_speaker_settings_offset,
				g_sound_effects_image->speaker_settings[_sound_speaker_front_left],
				sizeof(g_sound_effects_image->speaker_settings[0]));
			IDirectSound_GetEffectData(direct_sound, _image_effect_front_right, k_speaker_settings_offset,
				g_sound_effects_image->speaker_settings[_sound_speaker_front_right],
				sizeof(g_sound_effects_image->speaker_settings[0]));
			IDirectSound_GetEffectData(direct_sound, _image_effect_rear_left, k_speaker_settings_offset,
				g_sound_effects_image->speaker_settings[_sound_speaker_rear_left],
				sizeof(g_sound_effects_image->speaker_settings[0]));
			IDirectSound_GetEffectData(direct_sound, _image_effect_rear_right, k_speaker_settings_offset,
				g_sound_effects_image->speaker_settings[_sound_speaker_rear_right],
				sizeof(g_sound_effects_image->speaker_settings[0]));
		}
	}

	return result;
}
