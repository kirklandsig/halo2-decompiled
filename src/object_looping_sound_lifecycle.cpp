// @flags /O2 /Ob1 /arch:SSE /Gr
/* Setting up and resetting the looping sounds that objects, effects, impacts and scripts play, up to 1024 of
   them, when a game or a map starts or ends, with the fades of the sound classes that go with it. */

#include "base_definitions.h"
#include "globals.h"
#include "game_state_memory.h"
#include <string.h>
#include "object_queries.h"
#include "object_surface_lighting.h"
#include "game_state_module_callbacks.h"
#include "sound_looping_paths.h"
#include "sound_driver_voices_and_fades.h"
#include "sound_gain_curves.h"
#include "record_pool.h"
#include "sound_level_constants.h"

#define FALSE 0
#define TRUE 1

struct s_object;
class c_game_engine_interface;

extern s_record_pool *g_sound_sources;

struct s_looping_sound_source
{
	byte unknown00[0xc];
	long value0c;
	byte unknown10[0xbc - 0x10];
};

void sound_classes_fade_in_map(void);

static inline void data_make_valid_inlined(s_record_pool *data)
{
	data->valid = true;
	record_pool_release_all(data);
}

enum
{
	k_maximum_object_looping_sounds = 1024,
	k_object_looping_sound_size = 0x18,	/* s_looping_sound in object_looping_sound_playback.cpp */
	k_maximum_scenario_machine_portals = 128,
	k_sound_volume_count = 4	/* the gains at the head of s_sound_driver_volumes */
};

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
	g_object_looping_sounds = data_new_inlined("object looping sounds", k_maximum_object_looping_sounds, k_object_looping_sound_size, 0, g_game_state_allocator);
	g_object_looping_sound_globals = (s_looping_sound_globals *)game_state_reserve_block("object looping sounds", NULL, sizeof(s_looping_sound_globals));
}

// Empties the looping sounds for a new map and resets the portal scales, impulse slots, gains and filter.
// @retail 0x188870
void object_looping_sounds_initialize_for_new_map(void)
{
	s_record_pool *data = g_object_looping_sounds;

	if (data)
	{
		data_make_valid_inlined(data);

		s_looping_sound_globals *globals = g_object_looping_sound_globals;
		memset(globals->indices, 0xff, sizeof(globals->indices));
		globals->latest_sound_end_time = 0;
		globals->ducking_end_time = 0;

		short scale = real_to_short(0.0f);
		for (long j = 0; j < k_maximum_scenario_machine_portals; j++)
		{
			globals->scales[j] = scale;
		}
		memset(globals->slots, 0xff, sizeof(globals->slots));

		for (long k = 0; k < k_sound_volume_count; k++)
		{
			globals->gains[k] = 1.0f;
		}
		globals->filter_frequency = 8000;
		globals->filter_gain = 0.0f;
		sound_driver_set_volumes((s_sound_driver_volumes const *)globals->gains);
	}
	sound_classes_fade_in_map();
}

// @retail 0x188940
void object_looping_sounds_dispose_from_old_map(void)
{
	s_record_pool *data = g_object_looping_sounds;

	if (data && data->valid)
	{
		object_looping_sounds_before_load(0);
		data->valid = false;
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
		for (long i = 0; i < k_maximum_scenario_machine_portals; i++)
		{
			g_object_looping_sound_globals->scales[i] = scale;
		}
	}
}

PRIVATE real const volatile g_sound_match_end_ambient_gain = 0.2f;

// At the end of a multiplayer match, three ambient classes fade to 0.2 gain and the rest to silence.
// Both fades take one second.
// @retail 0x188cd0
void sound_classes_fade_on_finish(void)
{
	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
	{
		long decibels = sound_gain_to_decibels(0.0f);
		long const &value = decibels;
		sound_classes_fade_by_name("", value, 1.0f);
		decibels = sound_gain_to_decibels(g_sound_match_end_ambient_gain);
		sound_classes_fade_by_name("ambient_nature", decibels, 1.0f);
		decibels = sound_gain_to_decibels(g_sound_match_end_ambient_gain);
		sound_classes_fade_by_name("ambient_machinery", decibels, 1.0f);
		decibels = sound_gain_to_decibels(g_sound_match_end_ambient_gain);
		sound_classes_fade_by_name("ambient_computers", decibels, 1.0f);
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
		long const &value = decibels;
		sound_classes_fade_by_name("", value, 0.0f);
		decibels = sound_gain_to_decibels(g_math_real_one);
		_ReadWriteBarrier();
		sound_classes_fade_by_name("", decibels, 2.0f);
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
	real clamped = angle < 0.0f ? 0.0f : (angle > 3.1415927f ? 3.1415927f : angle);

	return real_to_short(clamped * 20860.438f);
}

// Returns the scale stored for a door portal, from 0 to 1, by which sound reaches the clusters behind it.
// @retail 0x18cac0
real sound_portal_get_obstruction(long index)
{
	long scale = g_object_looping_sound_globals->scales[index];

	if (scale == 0)
	{
		return 0.0f;
	}
	if (scale >= 0xffff)
	{
		return 1.0f;
	}
	return ((real)(0xffff - scale) * 0.0f + (real)scale) * (1.0f / 65535.0f);
}
