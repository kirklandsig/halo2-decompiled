// @flags /O2 /Ob1 /arch:SSE /Gr
/* The volumes of a map that kill what is inside: their switches, and the test of an object against them.
   biped_late_update applies fatal damage except on distributed clients. creature_late_update requests
   death for the damage update to handle. With damage settings, distributed clients clear the request
   without applying the kill. */

#include "base_definitions.h"
#include "globals.h"
#include "slot_handler.h"
#include "game_state_memory.h"
#include "kill_volumes.h"
#include <string.h>
#include "trigger_volumes.h"
#include <xmmintrin.h>

enum
{
	k_no_trigger_volume = 0xffff
};

/* The switches of the current map's kill volumes. A set bit in disabled_bits switches one off. */
s_kill_volume_globals *g_kill_volume_globals;

// Reserves the state in the game state memory, with no map active yet. Nothing reads the enabled flag:
// the containment test checks only the disable bits.
// @retail 0x1ec420
void kill_volumes_initialize(void)
{
	s_kill_volume_globals *globals =
		(s_kill_volume_globals *)game_state_reserve_block("unknown", "unknown", sizeof(s_kill_volume_globals));
	g_kill_volume_globals = globals;
	globals->enabled = false;
}

// Drops the pointer to the kill volume state.
// @retail 0x1ec470
void kill_volumes_dispose(void)
{
	g_kill_volume_globals = 0;
}

// Clears the disable bits and marks the new map active. Every kill volume starts switched on.
// @retail 0x1ec480
void kill_volumes_begin_map(void)
{
	s_kill_volume_globals *globals = g_kill_volume_globals;
	memset(globals->disabled_bits, 0, sizeof(globals->disabled_bits));
	globals->enabled = true;
}

// Marks the map inactive without changing the switches for individual volumes.
// @retail 0x1ec4b0
void kill_volumes_end_map(void)
{
	g_kill_volume_globals->enabled = false;
}

// Switches on the kill volume that belongs to a trigger volume, for hs_evaluate_kill_volume_enable.
// hs_evaluate_kill_volume_disable sets the disable bit itself.
// @retail 0x1ec4c0
void kill_volume_clear_disable_flag(long trigger_volume_index)
{
	if (trigger_volume_index != NONE)
	{
		s_scenario_trigger_volume *entry = g_scenario->trigger_volume_entries + trigger_volume_index;
		if (entry->kill_volume_index != NONE)
		{
			g_kill_volume_globals->disabled_bits[entry->kill_volume_index >> k_kill_volume_word_shift] &=
				~(1 << (entry->kill_volume_index & k_kill_volume_bit_mask));
		}
	}
}

// Returns true if the object's center is inside the enabled kill volume selected for this tick.
// The tick and the object's pool slot choose one volume. A disabled volume is skipped.
// A false result says nothing about the other volumes.
// @retail 0x1ec500
bool kill_volume_is_object_inside(long object_index)
{
	s_loaded_scenario *scenario = g_scenario;
	bool result = false;
	if (scenario->kill_volume_count > 0)
	{
		long index = (g_game_time_globals->game_time + (object_index & k_record_pool_index_mask)) % scenario->kill_volume_count;
		if (!(g_kill_volume_globals->disabled_bits[index >> k_kill_volume_word_shift] & (1 << (index & k_kill_volume_bit_mask))))
		{
			// Written this way to match the original's code. The trigger index is read unsigned, so NONE becomes
			// 0xffff.
			short const *const volume_reference = &scenario->kill_volume_triggers[index];
			short const *const *reference = &volume_reference;
			word volume = **reference;
			if (volume != k_no_trigger_volume)
				result = trigger_volume_contains_object(object_index, (short)volume);
		}
	}
	return result;
}
