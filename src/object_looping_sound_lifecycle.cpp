// @flags /O2 /Ob1 /arch:SSE /Gr
/* Setting up and resetting the looping sounds that objects, effects, impacts and scripts play, up to 1024 of
   them, when a game or a map starts or ends, with the fades of the sound classes that go with it. */

#include "base_definitions.h"
#include "globals.h"
#include "effects.h"
#include "game_state_memory.h"
#include <string.h>
#include "game_state_module_callbacks.h"
#include "sound_looping_paths.h"
#include "sound_driver_voices_and_fades.h"
#include "sound_gain_curves.h"
#include "record_pool.h"
#include "sound_level_constants.h"

void sound_classes_fade_in_map(void);

// For ambient loops the last two fields hold gain and cluster data; for detached loops source_index holds the end tick.
struct s_object_looping_sound_slot
{
	short salt;
	byte playback_state;
	char type;
	word flags;
	short attachment_index;
	real scale;
	long tag_index;
	long source_index;
	long function_name;
};
CHECK_SIZE(s_object_looping_sound_slot, 0x18);

enum
{
	k_maximum_object_looping_sounds = 1024,
	k_initial_filter_frequency = 8000,
	k_full_portal_scale = 0xffff
};

#define k_match_end_fade_seconds 1.0f
#define k_map_fade_in_seconds 2.0f
#define k_source_angle_limit 3.1415927f
#define k_source_angle_units_per_radian 20860.438f
#define k_portal_scale_range 65535.0f

static __forceinline short real_to_short(real value)
{
	long result;

	__asm
	{
		fld value
		fistp result
	}
	return (short)result;
}

// @retail 0x1887d0
void object_looping_sounds_initialize(void)
{
	g_object_looping_sounds = data_new_inlined("object looping sounds", k_maximum_object_looping_sounds,
		(long)sizeof(s_object_looping_sound_slot), 0, g_game_state_allocator);
	g_object_looping_sound_globals = (s_looping_sound_globals *)game_state_reserve_block(
		"object looping sounds", NULL, sizeof(s_looping_sound_globals));
}

// Empties the looping sounds for a new map and resets the portal scales, impulse slots, gains and filter.
// @retail 0x188870
void object_looping_sounds_initialize_for_new_map(void)
{
	s_record_pool *sounds = g_object_looping_sounds;

	if (sounds)
	{
		data_make_valid_inlined(sounds);

		s_looping_sound_globals *globals = g_object_looping_sound_globals;
		memset(globals->indices, 0xff, sizeof(globals->indices));
		globals->latest_sound_end_time = 0;
		globals->ducking_end_time = 0;

		short scale = real_to_short(0.0f);
		for (long j = 0; j < (long)(sizeof(globals->scales) / sizeof(globals->scales[0])); j++)
		{
			globals->scales[j] = scale;
		}
		memset(globals->slots, 0xff, sizeof(globals->slots));

		for (long k = 0; k < (long)(sizeof(globals->gains) / sizeof(globals->gains[0])); k++)
		{
			globals->gains[k] = 1.0f;
		}
		globals->filter_frequency = k_initial_filter_frequency;
		globals->filter_gain = 0.0f;
		sound_driver_set_volumes((s_sound_driver_volumes const *)globals->gains);
	}
	sound_classes_fade_in_map();
}

// @retail 0x188940
void object_looping_sounds_dispose_from_old_map(void)
{
	s_record_pool *sounds = g_object_looping_sounds;

	if (sounds && sounds->valid)
	{
		object_looping_sounds_before_load(0);
		sounds->valid = false;
		g_object_looping_sound_globals->latest_sound_end_time = 0;
		g_object_looping_sound_globals->ducking_end_time = 0;
	}
}

// @retail 0x188980
void object_looping_sounds_initialize_for_new_structure_bsp(void)
{
	if (g_object_looping_sound_globals)
	{
		sound_listener_update_environments(0.0f);

		short scale = real_to_short(0.0f);
		for (long i = 0; i < (long)(sizeof(g_object_looping_sound_globals->scales) / sizeof(word)); i++)
		{
			g_object_looping_sound_globals->scales[i] = scale;
		}
	}
}

// Volatile so sound_classes_fade_on_finish reloads and converts the gain for each ambient class.
PRIVATE real const volatile g_sound_match_end_ambient_gain = 0.2f;

// At the end of a multiplayer match, three ambient classes fade to 0.2 gain and the rest to silence.
// Both fades take one second.
// @retail 0x188cd0
void sound_classes_fade_on_finish(void)
{
	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
	{
		long decibels = sound_gain_to_decibels(0.0f);
		long const &silence = decibels;
		sound_classes_fade_by_name("", silence, k_match_end_fade_seconds);
		decibels = sound_gain_to_decibels(g_sound_match_end_ambient_gain);
		sound_classes_fade_by_name("ambient_nature", decibels, k_match_end_fade_seconds);
		decibels = sound_gain_to_decibels(g_sound_match_end_ambient_gain);
		sound_classes_fade_by_name("ambient_machinery", decibels, k_match_end_fade_seconds);
		decibels = sound_gain_to_decibels(g_sound_match_end_ambient_gain);
		sound_classes_fade_by_name("ambient_computers", decibels, k_match_end_fade_seconds);
	}
}

// The barrier in sound_classes_fade_in_map is there to match the original's code.
extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)
// On a new multiplayer map, sound fades in from silence over two seconds. Scripted player dialogue
// returns to full gain immediately.
// @retail 0x188d60
void sound_classes_fade_in_map(void)
{
	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
	{
		long decibels = sound_gain_to_decibels(0.0f);
		long const &silence = decibels;
		sound_classes_fade_by_name("", silence, 0.0f);
		decibels = sound_gain_to_decibels(g_math_real_one);
		_ReadWriteBarrier();
		sound_classes_fade_by_name("", decibels, k_map_fade_in_seconds);
		decibels = sound_gain_to_decibels(g_math_real_one);
		sound_classes_fade_by_name("scripted_dialog_player", decibels, 0.0f);
	}
}
#pragma function(_ReadWriteBarrier)

/* Packs an angle from 0 to pi, in radians, into a short from 0 to 65535 (read as unsigned).
   Marked inline to match the original's code in object_looping_sound_get_location. */
// @retail 0x188790
inline short sound_pack_source_angle(real angle)
{
	real clamped = angle < 0.0f ? 0.0f : (angle > k_source_angle_limit ? k_source_angle_limit : angle);

	return real_to_short(clamped * k_source_angle_units_per_radian);
}

// Returns the scale stored for a door portal, from 0 to 1, by which sound reaches the clusters behind it.
// @retail 0x18cac0
real sound_portal_get_obstruction(long machine_index)
{
	long scale = g_object_looping_sound_globals->scales[machine_index];

	if (scale == 0)
	{
		return 0.0f;
	}
	if (scale >= k_full_portal_scale)
	{
		return 1.0f;
	}
	return ((real)(k_full_portal_scale - scale) * 0.0f + (real)scale) * (1.0f / k_portal_scale_range);
}
