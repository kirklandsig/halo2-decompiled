// @flags /O2 /Ob1 /arch:SSE /Gr
/* OBJECT_LOOPING_SOUND_LIFECYCLE.CPP: the object looping sounds: the data array g_object_looping_sounds
   ("object looping sounds", 0x400 elements of 0x18 bytes) and the state
   g_object_looping_sound_globals (0x244 bytes); the lifecycle callbacks of entry 46, the sound
   class gains they reset, and the looping sound callbacks of the sound
   source tables */

#include "base_definitions.h"
#include "globals.h"
#include "game_state_memory.h"
#include <string.h>

#define FALSE 0
#define TRUE 1

struct s_object;
class c_engine_peer;

extern s_record_pool *g_sound_sources;

struct s_looping_sound_source
{
	byte unknown00[0xc];
	long value0c;
	byte unknown10[0xbc - 0x10];
};

s_object *object_try_get(long object_index, dword type_mask);
void unit_animation_clear_sound_trigger(long object_index, long value);
void __stdcall object_looping_sounds_before_load(dword flags);
void __stdcall sound_listener_update_environments(real value);
void sound_classes_fade_in_map(void);
struct s_sound_driver_volumes;
void sound_driver_set_volumes(s_sound_driver_volumes const *volumes);
long sound_gain_to_decibels(real gain);
void __stdcall sound_classes_fade_by_name(char const *name, long value_bits, real time);

static inline void data_make_valid_inlined(s_record_pool *data)
{
	data->valid = true;
	record_pool_release_all(data);
}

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
	g_object_looping_sounds = data_new_inlined("object looping sounds", 0x400, 0x18, 0, g_game_state_allocator);
	g_object_looping_sound_globals = (s_looping_sound_globals *)game_state_reserve_block("object looping sounds", NULL, sizeof(s_looping_sound_globals));
}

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
		for (long j = 0; j < 0x80; j++)
		{
			globals->scales[j] = scale;
		}
		memset(globals->slots, 0xff, sizeof(globals->slots));

		for (long k = 0; k < 4; k++)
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
		for (long i = 0; i < 0x80; i++)
		{
			g_object_looping_sound_globals->scales[i] = scale;
		}
	}
}

PRIVATE real const volatile g_45dc5c = 0.2f;
extern real const g_math_real_one;

// Fades sound classes over one second at game end, keeping three ambient classes at 20 percent gain.
// @retail 0x188cd0
void sound_classes_fade_on_finish(void)
{
	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
	{
		long local_0 = sound_gain_to_decibels(0.0f);
		long const &value = local_0;
		sound_classes_fade_by_name("", value, 1.0f);
		local_0 = sound_gain_to_decibels(g_45dc5c);
		sound_classes_fade_by_name("ambient_nature", local_0, 1.0f);
		local_0 = sound_gain_to_decibels(g_45dc5c);
		sound_classes_fade_by_name("ambient_machinery", local_0, 1.0f);
		local_0 = sound_gain_to_decibels(g_45dc5c);
		sound_classes_fade_by_name("ambient_computers", local_0, 1.0f);
	}
}

extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)
// Fades sound classes up over two seconds on a new map and restores scripted player dialogue immediately.
// @retail 0x188d60
void sound_classes_fade_in_map(void)
{
	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
	{
		long local_0 = sound_gain_to_decibels(0.0f);
		long const &value = local_0;
		sound_classes_fade_by_name("", value, 0.0f);
		local_0 = sound_gain_to_decibels(g_math_real_one);
		_ReadWriteBarrier();
		sound_classes_fade_by_name("", local_0, 2.0f);
		local_0 = sound_gain_to_decibels(g_math_real_one);
		sound_classes_fade_by_name("scripted_dialog_player", local_0, 0.0f);
	}
}
#pragma function(_ReadWriteBarrier)

/* inline: retail's one caller (object_looping_sound_get_location, two sites) treats this call as clobbering ECX
   and xmm0 (it keeps its object in EBX and re-zeroes xmm0 after each call), which this build reproduces only
   with the definition marked inline; the function itself stays out of line and byte-identical either way */
// @retail 0x188790
inline short sound_pack_source_angle(real angle)
{
	real clamped = angle < 0.0f ? 0.0f : (angle > 3.1415927f ? 3.1415927f : angle);

	return real_to_short(clamped * 20860.438f);
}

// Returns the stored door portal scale as a fraction between zero and one for cluster audibility.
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
