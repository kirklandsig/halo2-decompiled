// @flags /O2 /arch:SSE /Gr
/* Spawns the swarm that an effect asks for: works out its place, creates and activates its actor, notes the
   request in a slot of g_swarm_spawn_slots and launches the first creature. */

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "vector_magnitudes.h"
#include "squads.h"
#include "slot_handler.h"

struct s_actor_position_state;
struct s_squad_starting_location;

/* The placement that swarm_build_spawn_placement constructs and fills (there s_actor_position_state, 0x64
   bytes). With spawn_flags 2, swarm_spawn_creature throws each creature in a random direction; with 4, it
   faces the way that the placement gives. */
struct s_swarm_effect_placement
{
	long flags;
	point3f position;
	short field10;
	byte unknown12[2];
	real field14;
	real field18;
	long spawn_flags;
	short field20;
	short field22;
	short field24;
	byte unknown26[2];
	short field28;
	short field2a;
	short field2c;
	short creature_count;
	long field30;
	long field34;
	real field38;
	short field3c;
	short field3e;
	byte field40;
	byte unknown41[0x60 - 0x41];
	short field60;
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

/* The swarm (0x34 bytes). swarm.h has it as s_swarm. */
struct s_swarm_spawn_link
{
	byte unknown00[0x18];
	long first_creature_index;
	byte unknown1c[0x31 - 0x1c];
	bool may_have_spawn_slot;
	byte unknown32[2];
};

/* The actor, for its swarm (record_index). */
struct s_swarm_spawn_actor
{
	byte unknown000[0x1c];
	long record_index;
};

struct s_swarm_spawn_slot;
extern s_swarm_spawn_slot *g_swarm_spawn_slots;
extern s_record_pool *g_swarms;

bool swarm_build_spawn_placement(long source_object_index, short node_index, transform4x3f const *matrix, s_actor_position_state *placement);
long __stdcall actor_create_from_placement(long character_index, long squad_index, s_squad_starting_location const *placement, bool substitute);
bool actor_change_activation(long actor_index, bool active);
void swarm_launch_spawned_creature(short slot_index, long object_index);

static __forceinline s_swarm_spawn_actor *slot_actor_get(long actor_index)
{
	return (s_swarm_spawn_actor *)actor_datum_get(actor_index);
}

/* Steps the seed and returns a random number between lower and upper. */
static __forceinline real random_real_range(dword *seed, real lower, real upper)
{
	real random = random_next_real(seed, NULL, 0);
	return lower + (upper - lower) * random;
}

// Creates a swarm at the effect's place, fills the slot and launches the first creature at a random speed
// between the two given. The swarm has three creatures, thrown in random directions, if the delay is at most
// one tick, and otherwise a single one.
// @retail 0x2902b0
void __stdcall swarm_initialize_spawn_slot(long character_index, long delay_ticks, long source_object_index, long node_index,
	real minimum_speed, real maximum_speed, transform4x3f const *matrix, short slot_index)
{
	s_swarm_effect_placement placement;
	s_swarm_effect_spawn_slot *slot = &((s_swarm_effect_spawn_slot *)g_swarm_spawn_slots)[slot_index];
	bool placed = swarm_build_spawn_placement(source_object_index, (short)node_index, matrix, (s_actor_position_state *)&placement);
	if ((short)delay_ticks <= 1)
	{
		placement.spawn_flags = 2;
		placement.creature_count = 3;
	}
	if (!placed)
		return;

	long actor_index = actor_create_from_placement(character_index, NONE, (s_squad_starting_location const *)&placement, false);
	if (actor_index != NONE)
	{
		s_swarm_spawn_actor *actor = slot_actor_get(actor_index);
		actor_change_activation(actor_index, true);
		long record = actor->record_index;
		if (record != NONE)
		{
			s_swarm_spawn_link *group = &((s_swarm_spawn_link *)g_swarms->data)[record & 0xffff];
			group->may_have_spawn_slot = true;
			slot->transform = *matrix;
			slot->marker_index = (short)node_index;
			slot->object_index = source_object_index;
			slot->record_index = record;
			slot->definition_index = character_index;
			slot->minimum_launch_speed = minimum_speed;
			slot->count = (short)delay_ticks;
			slot->maximum_launch_speed = maximum_speed;
			real delay = random_real_range(&g_random_seeds->deterministic_seed, 0.1f, 0.5f) * g_game_time_globals->ticks_per_second;
			slot->ticks = (short)real_to_long(delay);
			swarm_launch_spawned_creature(slot_index, group->first_creature_index);
		}
	}
}
