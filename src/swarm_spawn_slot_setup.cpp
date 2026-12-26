// @flags /O2 /arch:SSE /Gr
/* Sets up a swarm for an effect, requests activation of its actor and records the source and
   launch settings in g_swarm_spawn_slots. */

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "squads.h"
#include "slot_handler.h"
#include "swarm_spawn_slot_setup.h"
#include "swarm.h"
#include "swarm_spawn_transform.h"
#include "actor_lifecycle.h"
#include "actor_state_and_controls.h"
#include "swarm_spawn_velocity.h"

enum
{
	k_instant_spawn_maximum_ticks = 1,
	k_swarm_spawn_throw_flag = 2,
	k_instant_spawn_creature_count = 3
};

#define k_spawn_interval_minimum_seconds 0.1f
#define k_spawn_interval_maximum_seconds 0.5f

// Keep this storage free of constructors. swarm_build_spawn_placement constructs the
// placement only after it validates the source node.
struct s_swarm_effect_placement
{
	long location_name;
	point3f position;
	short output_index;
	byte unknown12[2];
	real yaw;
	real pitch;
	long spawn_flags;
	short character_type_index;
	short main_armament_index;
	short backup_armament_index;
	byte unknown26[2];
	short vehicle_type_index;
	short vehicle_seat_mode;
	short grenade_type;
	short creature_count;
	long unit_variant;
	long vehicle_variant;
	real initial_move_distance;
	short placement_index;
	short initial_action;
	byte command_script_name;
	byte unknown41[0x60 - 0x41];
	short command_script_index;
	byte unknown62[2];
};

CHECK_SIZE(s_swarm_effect_placement, sizeof(s_actor_spawn_placement));
CHECK_OFFSET(s_swarm_effect_placement, spawn_flags, 0x1c);
CHECK_OFFSET(s_swarm_effect_placement, creature_count, 0x2e);

static __forceinline real random_real_range(dword *seed, real lower, real upper)
{
	real random = random_next_real(seed, NULL, 0);
	return lower + (upper - lower) * random;
}

// A delay of at most one tick requests three creatures thrown in random directions.
// Longer delays request one facing along the effect's forward axis. Each successful spawn goes
// to the front of the list, so the last creature added gets the new forward velocity.
// @retail 0x2902b0
void __stdcall swarm_initialize_spawn_slot(long character_index, long delay_ticks, long source_object_index, long node_index,
	real minimum_speed, real maximum_speed, transform4x3f const *matrix, short slot_index)
{
	s_swarm_effect_placement placement;
	s_swarm_spawn_slot *slot = &g_swarm_spawn_slots[slot_index];
	bool placed = swarm_build_spawn_placement(source_object_index, (short)node_index, matrix,
		(s_actor_spawn_placement *)&placement);
	if ((short)delay_ticks <= k_instant_spawn_maximum_ticks)
	{
		placement.spawn_flags = k_swarm_spawn_throw_flag;
		placement.creature_count = k_instant_spawn_creature_count;
	}
	if (!placed)
		return;

	long actor_index = actor_create_from_placement(character_index, NONE,
		(s_squad_starting_location const *)&placement, false);
	if (actor_index != NONE)
	{
		s_actor_datum *actor = actor_datum_get(actor_index);
		actor_change_activation(actor_index, true);
		long swarm_handle = actor->swarm_index;
		if (swarm_handle != NONE)
		{
			// Keep the indexed pool access here so the slot setup stays inline.
			s_swarm *swarm = &((s_swarm *)g_swarms->data)[swarm_handle & 0xffff];
			swarm->spawn_slot_reference = true;
			slot->transform = *matrix;
			slot->node_index = (short)node_index;
			slot->object_index = source_object_index;
			slot->swarm_handle = swarm_handle;
			slot->character_index = character_index;
			slot->minimum_launch_speed = minimum_speed;
			slot->event_delay_ticks = (short)delay_ticks;
			slot->maximum_launch_speed = maximum_speed;

			real interval_ticks = random_real_range(&g_random_seeds->deterministic_seed,
				k_spawn_interval_minimum_seconds, k_spawn_interval_maximum_seconds) * g_game_time_globals->ticks_per_second;
			slot->spawn_interval_ticks = (short)real_to_long(interval_ticks);
			swarm_launch_spawned_creature(slot_index, swarm->first_creature_index);
		}
	}
}
