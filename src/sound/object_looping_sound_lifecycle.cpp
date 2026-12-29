// @flags /O2 /Ob1 /arch:SSE /Gr
/* Setting up and resetting the looping sounds that objects, effects, impacts and scripts play, up to 1024 of
   them, when a game or a map starts or ends, with the fades of the sound classes that go with it. The last two
   functions pack an angle of a sound source's cone, the directions in which it is loudest, and read how much a
   door blocks sound. */

#include "looping_sound_tag_lookup.h"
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

enum
{
	k_maximum_object_looping_sounds = 1024,
	k_sound_none_fill = 0xff,
	k_full_portal_obstruction = 0xffff /* k_portal_obstruction_range as a whole number */
};

#define k_match_end_fade_seconds 1.0f
#define k_map_fade_in_seconds 2.0f
#define k_source_angle_limit 3.1415927f
#define k_source_angle_units_per_radian 20860.438f

// Rounds as real_to_long in x87_round.h does and keeps the low 16 bits.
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

// Reserves the pool of looping sounds and the sound settings they share in the saved game state.
// @retail 0x1887d0
void object_looping_sounds_initialize(void)
{
	g_object_looping_sounds = data_new_inlined("object looping sounds", k_maximum_object_looping_sounds,
		(long)sizeof(s_looping_sound_datum), 0, g_game_state_allocator);
	g_object_looping_sound_globals = (s_looping_sound_globals *)game_state_reserve_block(
		"object looping sounds", NULL, sizeof(s_looping_sound_globals));
}

// Empties the looping sound pool for a new map and resets door obstruction, gains and the filter.
// Resets each listener's detail loop and environment tag indices and the slots for one-shot sounds.
// Filling both arrays with 0xff sets the indices to NONE. A slot with tag_index equal to NONE is free.
// @retail 0x188870
void object_looping_sounds_initialize_for_new_map(void)
{
	s_record_pool *sounds = g_object_looping_sounds;

	if (sounds)
	{
		data_make_valid_inlined(sounds);

		s_looping_sound_globals *globals = g_object_looping_sound_globals;
		memset(globals->indices, k_sound_none_fill, sizeof(globals->indices));
		globals->latest_sound_end_time = 0;
		globals->ducking_end_time = 0;

		short obstruction = real_to_short(0.0f);
		for (long j = 0; j < (long)(sizeof(globals->portal_obstructions) / sizeof(globals->portal_obstructions[0])); j++)
		{
			globals->portal_obstructions[j] = obstruction;
		}
		// The fill covers the whole slot, even active. Only the tag marks an empty slot.
		memset(globals->slots, k_sound_none_fill, sizeof(globals->slots));

		for (long k = 0; k < (long)(sizeof(globals->gains) / sizeof(globals->gains[0])); k++)
		{
			globals->gains[k] = 1.0f;
		}
		globals->filter_frequency = k_default_filter_cutoff_hz;
		globals->filter_gain = 0.0f;
		// The four gains and the two filter settings after them have the layout of s_sound_driver_volumes.
		sound_driver_set_volumes((s_sound_driver_volumes const *)globals->gains);
	}
	sound_classes_fade_in_map();
}

// Invalidates the looping sound pool when a map ends and clears the sound end and ducking timers.
// First clears the mark of each loop that scripts reach by its tag, with the function that also does so before a load.
// The ducking timer tells the game how long to lower the volume of other sounds.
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

// Refreshes the listeners' sound environments and clears the stored obstruction of each door when another part of
// the map is loaded.
// @retail 0x188980
void object_looping_sounds_initialize_for_new_structure_bsp(void)
{
	if (g_object_looping_sound_globals)
	{
		sound_listener_update_environments(0.0f);

		short obstruction = real_to_short(0.0f);
		for (long i = 0; i < (long)(sizeof(g_object_looping_sound_globals->portal_obstructions) / sizeof(word)); i++)
		{
			g_object_looping_sound_globals->portal_obstructions[i] = obstruction;
		}
	}
}

// Volatile so sound_classes_fade_on_finish reloads and converts the gain for each ambient class.
PRIVATE real const volatile g_sound_match_end_ambient_gain = 0.2f;

// Fades every named sound class over one second when a multiplayer match ends. An empty name matches all of them.
// Ambient nature and machinery fade to 0.2 gain. The other named classes fade to silence.
// @retail 0x188cd0
void sound_classes_fade_on_finish(void)
{
	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
	{
		long decibel_bits = sound_gain_to_decibels(0.0f);
		long const &silence = decibel_bits;
		sound_classes_fade_by_name("", silence, k_match_end_fade_seconds);
		decibel_bits = sound_gain_to_decibels(g_sound_match_end_ambient_gain);
		sound_classes_fade_by_name("ambient_nature", decibel_bits, k_match_end_fade_seconds);
		decibel_bits = sound_gain_to_decibels(g_sound_match_end_ambient_gain);
		sound_classes_fade_by_name("ambient_machinery", decibel_bits, k_match_end_fade_seconds);
		decibel_bits = sound_gain_to_decibels(g_sound_match_end_ambient_gain);
		// As in the original, no sound class label matches this request.
		sound_classes_fade_by_name("ambient_computers", decibel_bits, k_match_end_fade_seconds);
	}
}

// The barrier in sound_classes_fade_in_map is there to match the original's code.
extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)
// Fades every named sound class in from silence over two seconds when a multiplayer map starts.
// An empty name matches all of them.
// @retail 0x188d60
void sound_classes_fade_in_map(void)
{
	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
	{
		long decibel_bits = sound_gain_to_decibels(0.0f);
		long const &silence = decibel_bits;
		sound_classes_fade_by_name("", silence, 0.0f);
		decibel_bits = sound_gain_to_decibels(g_math_real_one);
		_ReadWriteBarrier();
		sound_classes_fade_by_name("", decibel_bits, k_map_fade_in_seconds);
		decibel_bits = sound_gain_to_decibels(g_math_real_one);
		// As in the original, no sound class label matches this request.
		sound_classes_fade_by_name("scripted_dialog_player", decibel_bits, 0.0f);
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

// Returns the obstruction stored for a door portal, from 0 to 1, for sound from the clusters behind it.
// @retail 0x18cac0
real sound_portal_get_obstruction(long portal_reference)
{
	long obstruction = g_object_looping_sound_globals->portal_obstructions[portal_reference];

	if (obstruction == 0)
	{
		return 0.0f;
	}
	if (obstruction >= k_full_portal_obstruction)
	{
		return 1.0f;
	}
	// This blends from 0 to 1. The term multiplied by zero matches the original's code.
	return ((real)(k_full_portal_obstruction - obstruction) * 0.0f + (real)obstruction) * (1.0f / k_portal_obstruction_range);
}
