// @flags /O2 /Gr
/* The release creature behavior (type 0x77): the actor's biped moves on for two to four seconds, then it
   tries to release a creature and the biped is marked to die. The step that creates the creature is in
   actor_behavior_release_creature_spawn.cpp. */

#include "string_handles.h"
#include "base_definitions.h"
#include "slot_handler.h"
#include "ai_object_iterators.h"
#include "actor_behavior_release_creature.h"
#include "actor_behavior_release_creature_spawn.h"

/* The timer counts down in ticks to the attempt to release the creature. */
struct s_slot_77_state
{
	s_slot_header header;
	short timer;
	byte unknown0e[0x40 - 0xe];
};

short __stdcall actor_behavior_release_creature_priority(long actor_index);
bool __stdcall actor_behavior_release_creature_start(long actor_index, s_slot *slot);
void __stdcall actor_behavior_release_creature_update_movement(long actor_index, s_slot *slot);

s_slot_handler_2 g_actor_behavior_release_creature =
{
	{
		0x77, 2, NONE, -2, 0,
		actor_behavior_release_creature_priority, actor_behavior_release_creature_evaluate, actor_behavior_release_creature_start, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	0, 0, actor_behavior_release_creature_update_movement
};

// Gives priority 3 when the actor's unit is a biped with bits 0 and 1 of its combat restrictions set.
// Destroyed parts of the body set these bits, and a body that has both is of no use to a swarm
// (prop_ref_is_usable_body).
// @retail 0x256b00
short __stdcall actor_behavior_release_creature_priority(long actor_index)
{
	short result = 0;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->unit_index != NONE)
	{
		s_object_header_view *header = object_header_get(actor->unit_index);
		s_handler_object_view *object = handler_object_get(actor->unit_index);

		if (!header->type && (object->combat_restrictions & 1) && (object->combat_restrictions & 2))
		{
			result = 3;
		}
	}
	return result;
}

// Starts a random delay of two to four seconds.
// @retail 0x256b60
bool __stdcall actor_behavior_release_creature_start(long actor_index, s_slot *slot)
{
	s_slot_77_state *state = (s_slot_77_state *)slot;
	real seconds = (slot_random() + 1.f) * 2.f;
	state->timer = (short)real_to_long(seconds * g_game_time_globals->ticks_per_second);
	return true;
}

// Keeps the actor moving the way it faces, in animation mode 0x6000085.
// @retail 0x257010
void __stdcall actor_behavior_release_creature_update_movement(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	actor->has_direct_movement = true;
	actor->direct_movement_vector = actor->forward;
	actor->requested_animation_mode = _animation_mode_after_script;
	*(short *)actor->axis_override = 0;
}
