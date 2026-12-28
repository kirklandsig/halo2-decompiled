// @flags /O2 /Gr
// The release creature behavior, in which a biped that can neither strike nor fire tries to set free the
// creature named in its tag and then dies. This file holds the handler, the priority, the random delay and
// the walk. The biped walks on until actor_behavior_release_creature_evaluate, in
// actor_behavior_release_creature_spawn.cpp, tries to release the creature and marks the unit or its swarm
// to die.

#include "string_handles.h"
#include "base_definitions.h"
#include "damage.h"
#include "actor_behavior.h"
#include "actor_path_maneuvers.h"
#include "ai_object_iterators.h"
#include "actor_behavior_release_creature.h"
#include "actor_behavior_release_creature_spawn.h"

#define k_minimum_release_delay_seconds 2.f

struct s_release_creature_slot
{
	s_slot_header header;
	short release_ticks;
	byte unknown0e[sizeof(s_slot) - 0xe];
};

CHECK_SIZE(s_release_creature_slot, sizeof(s_slot));

short __stdcall actor_behavior_release_creature_priority(long actor_index);
bool __stdcall actor_behavior_release_creature_start(long actor_index, s_slot *slot);
void __stdcall actor_behavior_release_creature_update_movement(long actor_index, s_slot *slot);

s_slot_action_handler g_actor_behavior_release_creature =
{
	{
		_behavior_release_creature, _slot_action, NONE, k_initial_decision_stamp, 0,
		actor_behavior_release_creature_priority, actor_behavior_release_creature_evaluate,
			actor_behavior_release_creature_start, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	0, 0, actor_behavior_release_creature_update_movement
};

// Gives priority 3 when the actor's unit is a biped with both melee and firing restricted.
// Destroyed parts of the body set these flags, and a body with both is of no use to a swarm
// (prop_ref_is_usable_body).
// @retail 0x256b00
short __stdcall actor_behavior_release_creature_priority(long actor_index)
{
	short result = k_actor_priority_none;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->unit_index != NONE)
	{
		s_object_header_view *header = object_header_get(actor->unit_index);
		s_object_controller_view *object = object_controller_view_get(actor->unit_index);

		if (header->type == _object_kind_biped &&
			(object->ai_combat_flags & k_combat_restriction_restrict_melee) &&
			(object->ai_combat_flags & k_combat_restriction_no_firing))
		{
			result = k_actor_priority_high;
		}
	}
	return result;
}

// Starts a random delay of two to four seconds and always returns true.
// @retail 0x256b60
bool __stdcall actor_behavior_release_creature_start(long actor_index, s_slot *slot)
{
	s_release_creature_slot *state = (s_release_creature_slot *)slot;
	real seconds = (slot_random() + 1.f) * k_minimum_release_delay_seconds;
	state->release_ticks = (short)real_to_long(seconds * g_game_time_globals->ticks_per_second);
	return true;
}

// Makes the actor walk forward while the release timer runs. No script takes part here.
// _animation_mode_after_script is also the stance of the intermediate activity level.
// @retail 0x257010
void __stdcall actor_behavior_release_creature_update_movement(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	actor->has_direct_movement = true;
	actor->direct_movement_vector = actor->forward;
	actor->requested_animation_mode = _animation_mode_after_script;
	actor->axis_override = _movement_axis_forward;
}
