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

/* network_voice.cpp */
void voice_xhv_dispose(c_voice_xhv *xhv);
void voice_start_engine(void);

/* the sound driver (sound_driver_voices_and_fades.cpp) */
short sound_driver_voice_new(dword flags, dword input_mixbin);

/* an effect, and which entry of its input_mixbins to use */
struct s_effect_mixbin
{
	long effect;
	long parameter;
};

const s_effect_mixbin g_sound_effect_input_mixbin_table[5] =
{
	{ 1, 1 },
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
   but the last test lets only effect 1 through. Does nothing if the image does not have 15 effects. */
// @retail 0x191420
void sound_effects_create_input_voices(LPDIRECTSOUND direct_sound)
{
	if (g_sound_effects_image->description->dwEffectCount == 15)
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
			if ((1 << g_sound_effect_input_mixbin_table[i].effect) & 2 && mixbin != NONE)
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
	case 0x1300012d:
		result = 0xd;
		break;
	case 0x14000135:
		result = 0xe;
		break;
	case 0x1600013c:
		result = 0x1b;
		break;
	case 0x1600013d:
		result = 0x1c;
		break;
	case 0x1600013e:
		result = 0x1d;
		break;
	case 0x1600013f:
		result = 0x1e;
		break;
	}

	return result;
}

// Gets a mask of the processor effects that a named sound effect uses, bit n for effect n. index is a
// speaker from 0 to 3, or NONE for all; only the name 0x11000138 has effects for single speakers.
// @retail 0x191660
dword sound_effect_get_dsp_mask(long string_handle, long index)
{
	dword result = 0;

	if (index == NONE)
	{
		if (string_handle != 0x11000138)
		{
			if (string_handle != 0x17000137)
			{
				if (string_handle != 0x18000136)
				{
					if (string_handle == 0x1300012d)
						result = 2;
				}
				else
					result = 0x30;
			}
			else
				result = 0xc0;
		}
		else
			result = 0xf0;
	}
	else if (string_handle == 0x11000138)
	{
		switch (index)
		{
		case 0:
			result = 0x10;
			break;
		case 1:
			result = 0x20;
			break;
		case 2:
			result = 0x40;
			break;
		case 3:
			result = 0x80;
			break;
		}
	}

	return result;
}

s_voice_effects *g_sound_effects_image;

// Puts the saved settings back into the four speaker effects, 4 to 7, and marks none of them as in use. The
// original tests the image for NULL only after it has used it.
// @retail 0x191270
void sound_effects_restore_defaults(void)
{
	LPDIRECTSOUND direct_sound = (LPDIRECTSOUND)g_sound_driver_globals->direct_sound;

	IDirectSound_SetEffectData(direct_sound, 4, 0x20, g_sound_effects_image->effects[0], 8, DSFX_IMMEDIATE);
	IDirectSound_SetEffectData(direct_sound, 5, 0x20, g_sound_effects_image->effects[1], 8, DSFX_IMMEDIATE);
	IDirectSound_SetEffectData(direct_sound, 6, 0x20, g_sound_effects_image->effects[2], 8, DSFX_IMMEDIATE);
	IDirectSound_SetEffectData(direct_sound, 7, 0x20, g_sound_effects_image->effects[3], 8, DSFX_IMMEDIATE);
	if (g_sound_effects_image)
	{
		g_sound_effects_image->previous_changed = 0;
		g_sound_effects_image->changed = 0;
	}
}

// Puts the saved settings back into the speaker effects that sounds changed in the last frame but not in this
// one. sound_driver_end_frame calls it.
// @retail 0x191550
void sound_effects_restore_unused(void)
{
	dword changed = g_sound_effects_image->previous_changed & ~g_sound_effects_image->changed;
	LPDIRECTSOUND direct_sound = (LPDIRECTSOUND)g_sound_driver_globals->direct_sound;

	if (changed & 0x10)
		IDirectSound_SetEffectData(direct_sound, 4, 0x20, g_sound_effects_image->effects[0], 8, DSFX_IMMEDIATE);
	if (changed & 0x20)
		IDirectSound_SetEffectData(direct_sound, 5, 0x20, g_sound_effects_image->effects[1], 8, DSFX_IMMEDIATE);
	if (changed & 0x40)
		IDirectSound_SetEffectData(direct_sound, 6, 0x20, g_sound_effects_image->effects[2], 8, DSFX_IMMEDIATE);
	if (changed & 0x80)
		IDirectSound_SetEffectData(direct_sound, 7, 0x20, g_sound_effects_image->effects[3], 8, DSFX_IMMEDIATE);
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

		location.dwI3DL2ReverbIndex = 9;
		location.dwCrosstalkIndex = 10;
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
		location.dwI3DL2ReverbIndex = 9;
		location.dwCrosstalkIndex = 10;
		if (SUCCEEDED(XAudioDownloadEffectsImage("DSPImage", &location, XAUDIO_DOWNLOADFX_XBESECTION, &effects->description)))
			result = true;
		XFreeSection("DSPImage");

		if (result)
		{
			IDirectSound_GetEffectData(direct_sound, 4, 0x20, g_sound_effects_image->effects[0], 8);
			IDirectSound_GetEffectData(direct_sound, 5, 0x20, g_sound_effects_image->effects[1], 8);
			IDirectSound_GetEffectData(direct_sound, 6, 0x20, g_sound_effects_image->effects[2], 8);
			IDirectSound_GetEffectData(direct_sound, 7, 0x20, g_sound_effects_image->effects[3], 8);
		}
	}

	return result;
}
