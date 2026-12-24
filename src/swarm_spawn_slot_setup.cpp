// @flags /O2 /arch:SSE /Gr
/* SWARM_SPAWN_SLOT_SETUP.CPP: placing one creature group at a slot of the table at
   g_swarm_spawn_slots: its placement is read from an object marker (0x2907d0), the actor
   is spawned through 0x1e0850 (inlined here), activated, and the slot filled. */
#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "vector_magnitudes.h"
#include "squads.h"
#include "slot_handler.h"

struct s_actor_position_state;
struct s_squad_starting_location;

/* the placement 0x2907d0 fills (s_actor_position_state, 0x64 bytes), read here without its constructor */
struct s_swarm_effect_placement
{
	long flags;
	point3f position;
	short field10;
	byte unknown12[2];
	real field14;
	real field18;
	long field1c;
	short field20;
	short field22;
	short field24;
	byte unknown26[2];
	short field28;
	short field2a;
	short field2c;
	short field2e;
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

/* a slot of the table at g_swarm_spawn_slots (0x50 bytes) */
struct s_swarm_effect_spawn_slot
{
	long object_index;
	short marker_index;
	byte unknown06[2];
	transform4x3f transform;
	long definition_index;
	real field_40;
	real field_44;
	long record_index;
	short count;
	short ticks;
};

/* a record of g_swarms (0x34 bytes) */
struct s_swarm_spawn_link
{
	byte unknown00[0x18];
	long field_18;
	byte unknown1c[0x31 - 0x1c];
	bool field_31;
	byte unknown32[2];
};

/* the actor fields read here */
struct s_swarm_spawn_actor
{
	byte unknown000[0x1c];
	long record_index;
};

struct s_swarm_spawn_slot;
extern s_swarm_spawn_slot *g_swarm_spawn_slots;
extern s_record_pool *g_swarms;

bool swarm_build_spawn_placement(long arg_0, short arg_1, transform4x3f const *arg_2, s_actor_position_state *arg_3);
long __stdcall actor_create_from_placement(long character_index, long squad_index, s_squad_starting_location const *placement, bool substitute);
bool actor_change_activation(long actor_index, bool active);
void swarm_launch_spawned_creature(short arg_0, long arg_1);

static __forceinline s_swarm_spawn_actor *slot_actor_get(long actor_index)
{
	return (s_swarm_spawn_actor *)actor_datum_get(actor_index);
}

/* a real drawn between lower and upper from a seed */
static __forceinline real random_real_range(dword *seed, real lower, real upper)
{
	real random = random_next_real(seed, NULL, 0);
	return lower + (upper - lower) * random;
}

// Creates and activates a swarm at the effect location, fills its slot and launches the first member.
// @retail 0x2902b0
void __stdcall swarm_initialize_spawn_slot(long arg_0, long arg_1, long arg_2, long arg_3,
	real arg_4, real arg_5, transform4x3f const *arg_6, short arg_7)
{
	s_swarm_effect_placement placement;
	s_swarm_effect_spawn_slot *slot = &((s_swarm_effect_spawn_slot *)g_swarm_spawn_slots)[arg_7];
	bool placed = swarm_build_spawn_placement(arg_2, (short)arg_3, arg_6, (s_actor_position_state *)&placement);
	if ((short)arg_1 <= 1)
	{
		placement.field1c = 2;
		placement.field2e = 3;
	}
	if (!placed)
		return;

	long actor_index = actor_create_from_placement(arg_0, NONE, (s_squad_starting_location const *)&placement, false);
	if (actor_index != NONE)
	{
		s_swarm_spawn_actor *actor = slot_actor_get(actor_index);
		actor_change_activation(actor_index, true);
		long record = actor->record_index;
		if (record != NONE)
		{
			s_swarm_spawn_link *group = &((s_swarm_spawn_link *)g_swarms->data)[record & 0xffff];
			group->field_31 = true;
			slot->transform = *arg_6;
			slot->marker_index = (short)arg_3;
			slot->object_index = arg_2;
			slot->record_index = record;
			slot->definition_index = arg_0;
			slot->field_40 = arg_4;
			slot->count = (short)arg_1;
			slot->field_44 = arg_5;
			real delay = random_real_range(&g_random_seeds->unknown0, 0.1f, 0.5f) * g_game_time_globals->field_2_3;
			slot->ticks = (short)real_to_long(delay);
			swarm_launch_spawned_creature(arg_7, group->field_18);
		}
	}
}
