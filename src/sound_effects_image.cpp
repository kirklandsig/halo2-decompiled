// @flags /O2 /Gr
/* Loads the effects image into the sound processor and maps named effects to mix bins and processor
   effects. Restores the saved speaker settings when sounds stop using them. */

#include "base_definitions.h"
#include <xtl.h>
#include <string.h>
#include "crc.h"
#include "movie_player.h"
#include "network_voice.h"

#include "pool_storage.h"
#include "sound_effects_image.h"
#include "sound_mixbins.h"
#include "sound_speaker_gains.h"
#include "record_pool.h"


/* the sound driver (sound_driver_voices_and_fades.cpp) */
short sound_driver_voice_new(dword flags, dword input_mixbin);

enum
{
	k_front_speaker_effects_mask = (1 << _image_effect_front_left) | (1 << _image_effect_front_right),
	k_rear_speaker_effects_mask = (1 << _image_effect_rear_left) | (1 << _image_effect_rear_right),
	k_speaker_settings_offset = 0x20	/* where the state of a speaker effect has its settings */
};

/* The effect index and the slot in its input_mixbins array. The four entries after effect 1
   start at the voice engine's first effect (k_first_voice_image_effect in network_voice.cpp). */
struct s_effect_mixbin
{
	long effect;
	long parameter;
};

const s_effect_mixbin g_sound_effect_input_mixbin_table[5] =
{
	{ _image_effect_1, 1 },
	{ 0xb, 1 },
	{ 0xc, 1 },
	{ 0xd, 1 },
	{ 0xe, 1 },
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
	DWORD input_mixbins[10];
};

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
		result = (address - first) >> 5;

	return result;
}

/* Creates a voice that reads the input mix bin of effect 1. The other effects of the table are looked up too,
   but the last test lets only effect 1 through. Does nothing if the image does not have the expected number of effects. */
// @retail 0x191420
void sound_effects_create_input_voices(LPDIRECTSOUND direct_sound)
{
	if (g_sound_effects_image->description->dwEffectCount == k_image_effect_count)
	{
		for (long i = 0; i < sizeof(g_sound_effect_input_mixbin_table) / sizeof(g_sound_effect_input_mixbin_table[0]); i++)
		{
			s_effect_state state;
			dword address;
			long mixbin;

			IDirectSound_GetEffectData(direct_sound, g_sound_effect_input_mixbin_table[i].effect, 0, &state, sizeof(state));
			address = state.input_mixbins[g_sound_effect_input_mixbin_table[i].parameter];
			mixbin = mixbin_from_address(address, 0xc00, 0xfe0);
			if (mixbin == NONE)
				mixbin = mixbin_from_address(address, 0x1400, 0x17e0);
			if ((1 << g_sound_effect_input_mixbin_table[i].effect) & (1 << _image_effect_1) && mixbin != NONE)
				sound_driver_voice_new(0, mixbin);
		}
	}
}

// Gets the mix bin an effect of the given name plays into, or NONE.
// @retail 0x1914f0
long sound_effect_get_mixbin(long string_handle)
{
	long result = NONE;

	switch (string_handle)
	{
	case _sound_effect_component_1:
		result = 13;
		break;
	case _sound_effect_component_impulse:
		result = _mixbin_impulse;
		break;
	case _sound_effect_component_mixbin_27:
		result = 27;
		break;
	case _sound_effect_component_mixbin_28:
		result = 28;
		break;
	case _sound_effect_component_mixbin_29:
		result = 29;
		break;
	case _sound_effect_component_mixbin_30:
		result = 30;
		break;
	}

	return result;
}

// Bit n selects processor effect n. NONE requests the whole component. Only
// _sound_effect_component_speakers accepts a single speaker (e_sound_speaker, excluding the center).
// @retail 0x191660
dword sound_effect_get_dsp_mask(long string_handle, long speaker)
{
	dword result = 0;

	if (speaker == NONE)
	{
		if (string_handle != _sound_effect_component_speakers)
		{
			if (string_handle != _sound_effect_component_rear_speakers)
			{
				if (string_handle != _sound_effect_component_front_speakers)
				{
					if (string_handle == _sound_effect_component_1)
						result = 1 << _image_effect_1;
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
		switch (speaker)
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

// Restores all four speaker effects and clears both frames' use masks.
// The image must already exist. The NULL check guards only the mask clears.
// @retail 0x191270
void sound_effects_restore_defaults(void)
{
	LPDIRECTSOUND direct_sound = (LPDIRECTSOUND)g_sound_driver_globals->direct_sound;

	IDirectSound_SetEffectData(direct_sound, _image_effect_front_left, k_speaker_settings_offset,
		g_sound_effects_image->effects[_sound_speaker_front_left], sizeof(g_sound_effects_image->effects[0]), DSFX_IMMEDIATE);
	IDirectSound_SetEffectData(direct_sound, _image_effect_front_right, k_speaker_settings_offset,
		g_sound_effects_image->effects[_sound_speaker_front_right], sizeof(g_sound_effects_image->effects[0]), DSFX_IMMEDIATE);
	IDirectSound_SetEffectData(direct_sound, _image_effect_rear_left, k_speaker_settings_offset,
		g_sound_effects_image->effects[_sound_speaker_rear_left], sizeof(g_sound_effects_image->effects[0]), DSFX_IMMEDIATE);
	IDirectSound_SetEffectData(direct_sound, _image_effect_rear_right, k_speaker_settings_offset,
		g_sound_effects_image->effects[_sound_speaker_rear_right], sizeof(g_sound_effects_image->effects[0]), DSFX_IMMEDIATE);
	if (g_sound_effects_image)
	{
		g_sound_effects_image->previous_changed = 0;
		g_sound_effects_image->changed = 0;
	}
}

// At the end of the frame, restore speaker effects used last frame and unused this frame.
// sound_driver_apply_effect_blocks marks an effect as used even when its settings already match.
// @retail 0x191550
void sound_effects_restore_unused(void)
{
	dword restore_mask = g_sound_effects_image->previous_changed & ~g_sound_effects_image->changed;
	LPDIRECTSOUND direct_sound = (LPDIRECTSOUND)g_sound_driver_globals->direct_sound;

	if (restore_mask & (1 << _image_effect_front_left))
		IDirectSound_SetEffectData(direct_sound, _image_effect_front_left, k_speaker_settings_offset,
			g_sound_effects_image->effects[_sound_speaker_front_left], sizeof(g_sound_effects_image->effects[0]), DSFX_IMMEDIATE);
	if (restore_mask & (1 << _image_effect_front_right))
		IDirectSound_SetEffectData(direct_sound, _image_effect_front_right, k_speaker_settings_offset,
			g_sound_effects_image->effects[_sound_speaker_front_right], sizeof(g_sound_effects_image->effects[0]), DSFX_IMMEDIATE);
	if (restore_mask & (1 << _image_effect_rear_left))
		IDirectSound_SetEffectData(direct_sound, _image_effect_rear_left, k_speaker_settings_offset,
			g_sound_effects_image->effects[_sound_speaker_rear_left], sizeof(g_sound_effects_image->effects[0]), DSFX_IMMEDIATE);
	if (restore_mask & (1 << _image_effect_rear_right))
		IDirectSound_SetEffectData(direct_sound, _image_effect_rear_right, k_speaker_settings_offset,
			g_sound_effects_image->effects[_sound_speaker_rear_right], sizeof(g_sound_effects_image->effects[0]), DSFX_IMMEDIATE);

	g_sound_effects_image->previous_changed = g_sound_effects_image->changed;
	g_sound_effects_image->changed = 0;
}

/* Loads the effects image into the sound processor again, after a reset of the processor or from a script.
   If both voice systems are initialized, it shuts down the voice engine before the download.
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

// Loads the effects image into the sound processor and saves the settings of its four speaker effects. The
// memory for them comes from the static memory pool. False when the image cannot be loaded.
// @retail 0x191300
bool sound_effects_load_image(LPDIRECTSOUND direct_sound)
{
	bool result = false;

	if (XLoadSection("DSPImage"))
	{
		byte *top = (byte *)(g_game_state_block.size + g_game_state_block.base);
		s_voice_effects *effects = (s_voice_effects *)(((dword)top + 3) & ~3);
		long aligned_size = ((byte *)effects - top) + sizeof(s_voice_effects);
		DSEFFECTIMAGELOC location;

		g_game_state_block.size += aligned_size;
		crc32_add_bytes(&g_game_state_block.checksum, &aligned_size, sizeof(aligned_size));
		memset(effects->indices, 0xff, sizeof(effects->indices));
		short *changed = (short *)&effects->changed;
		*changed = 0;
		effects->previous_changed = 0;
		g_sound_effects_image = effects;
		location.dwI3DL2ReverbIndex = _image_effect_first_reverb;
		location.dwCrosstalkIndex = _image_effect_crosstalk;
		if (SUCCEEDED(XAudioDownloadEffectsImage("DSPImage", &location, XAUDIO_DOWNLOADFX_XBESECTION, &effects->description)))
			result = true;
		XFreeSection("DSPImage");

		if (result)
		{
			IDirectSound_GetEffectData(direct_sound, _image_effect_front_left, k_speaker_settings_offset,
				g_sound_effects_image->effects[_sound_speaker_front_left], sizeof(g_sound_effects_image->effects[0]));
			IDirectSound_GetEffectData(direct_sound, _image_effect_front_right, k_speaker_settings_offset,
				g_sound_effects_image->effects[_sound_speaker_front_right], sizeof(g_sound_effects_image->effects[0]));
			IDirectSound_GetEffectData(direct_sound, _image_effect_rear_left, k_speaker_settings_offset,
				g_sound_effects_image->effects[_sound_speaker_rear_left], sizeof(g_sound_effects_image->effects[0]));
			IDirectSound_GetEffectData(direct_sound, _image_effect_rear_right, k_speaker_settings_offset,
				g_sound_effects_image->effects[_sound_speaker_rear_right], sizeof(g_sound_effects_image->effects[0]));
		}
	}

	return result;
}
