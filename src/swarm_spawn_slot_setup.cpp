// @flags /O2 /arch:SSE /Gr
/* Sets up a swarm for an effect, requests activation of its actor and records the source and
   launch settings in g_swarm_spawn_slots. */

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "vector_magnitudes.h"
#include "squads.h"
#include "slot_handler.h"
#include "swarm_spawn_slot_setup.h"
#include "swarm.h"
#include "ai_object_iterators.h"
#include "swarm_spawn_transform.h"
#include "actor_lifecycle.h"
#include "actor_state_and_controls.h"
#include "swarm_spawn_velocity.h"

enum
{
	k_instant_spawn_maximum_ticks = 1,
	k_swarm_spawn_random_throw_flag = 2,
	k_instant_spawn_creature_count = 3
};

#define k_spawn_interval_minimum_seconds 0.1f
#define k_spawn_interval_maximum_seconds 0.5f

struct s_squad_starting_location;

/* swarm_build_spawn_placement fills this 0x64-byte record as an s_actor_spawn_placement.
   With k_swarm_spawn_random_throw_flag, swarm_spawn_creature throws each creature in a random direction.
   With 4, the creature faces the direction given by the placement. */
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

/* A slot of g_swarm_spawn_slots (0x50 bytes). marker_index is the node of the object, count the delay of the
   effect in ticks, ticks a random time of 0.1 to 0.5 seconds. */
struct s_swarm_effect_spawn_slot
{
	long object_index;
	short marker_index;
	byte unknown06[2];
	transform4x3f transform;
	long definition_index;
	real minimum_launch_speed;
	real maximum_launch_speed;
	long record_index;
	short count;
	short ticks;
};

static __forceinline s_actor_datum *slot_actor_get(long actor_index)
{
	return actor_datum_get(actor_index);
}

/* Steps the seed and returns a random number between lower and upper. */
static __forceinline real random_real_range(dword *seed, real lower, real upper)
{
	real random = random_next_real(seed, NULL, 0);
	return lower + (upper - lower) * random;
}

// A delay of at most one tick requests three creatures thrown in random directions.
// Longer delays request one facing along the effect's forward axis. In either case the first
// creature in the list gets a new forward velocity at a random speed within the given limits.
// @retail 0x2902b0
void __stdcall swarm_initialize_spawn_slot(long character_index, long delay_ticks, long source_object_index, long node_index,
	real minimum_speed, real maximum_speed, transform4x3f const *matrix, short slot_index)
{
	s_swarm_effect_placement placement;
	s_swarm_effect_spawn_slot *slot = &((s_swarm_effect_spawn_slot *)g_swarm_spawn_slots)[slot_index];
	bool placed = swarm_build_spawn_placement(source_object_index, (short)node_index, matrix, (s_actor_spawn_placement *)&placement);
	if ((short)delay_ticks <= k_instant_spawn_maximum_ticks)
	{
		placement.spawn_flags = k_swarm_spawn_random_throw_flag;
		placement.creature_count = k_instant_spawn_creature_count;
	}
	if (!placed)
		return;

	long actor_index = actor_create_from_placement(character_index, NONE, (s_squad_starting_location const *)&placement, false);
	if (actor_index != NONE)
	{
		s_actor_datum *actor = slot_actor_get(actor_index);
		actor_change_activation(actor_index, true);
		long swarm_handle = actor->swarm_index;
		if (swarm_handle != NONE)
		{
			s_swarm *swarm = &((s_swarm *)g_swarms->data)[swarm_handle & 0xffff];
			swarm->spawn_slot_reference = true;
			slot->transform = *matrix;
			slot->marker_index = (short)node_index;
			slot->object_index = source_object_index;
			slot->record_index = swarm_handle;
			slot->definition_index = character_index;
			slot->minimum_launch_speed = minimum_speed;
			slot->count = (short)delay_ticks;
			slot->maximum_launch_speed = maximum_speed;
			real delay = random_real_range(&g_random_seeds->deterministic_seed, k_spawn_interval_minimum_seconds, k_spawn_interval_maximum_seconds) * g_game_time_globals->ticks_per_second;
			slot->ticks = (short)real_to_long(delay);
			swarm_launch_spawned_creature(slot_index, swarm->first_creature_index);
		}
	}
}
