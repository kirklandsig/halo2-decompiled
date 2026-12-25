// @flags /O2 /arch:SSE /Gr
/* The impulse reaction behavior (type 0x80): a strong impulse briefly puts the actor in a reaction pose. */
#include "base_definitions.h"
#include "slot_handler.h"
#include "actor_behavior_impulse_reaction.h"
#include "character_tag_accessors.h"
#include "x87_round.h"

/* The behavior's state: the ticks left and the direction of the impulse. */
struct s_slot_80
{
	s_slot_header header;
	short ticks;
	byte unknown0e[2];
	vector3f vector;
	byte unknown1c[0x40 - 0x1c];
};

/* The part of the character's vitality settings read here: the bounds of the reaction time in seconds. */
struct s_bounds_view
{
	byte unknown00[0x54];
	real lower;
	real upper;
};

// Returns priority three if the actor has received an impulse above its character's reaction threshold.
// @retail 0x1b7740
short __stdcall actor_behavior_impulse_priority(long actor_index)
{
	short result = 0;

	if (actor_get(actor_index)->has_pending_impulse)
		result = 3;
	return result;
}

// Saves the impulse direction; its strength scales the random part of the time above the lower bound.
// @retail 0x1b7770
bool __stdcall actor_behavior_impulse_start(long actor_index, s_slot *slot)
{
	bool result = false;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->has_pending_impulse)
	{
		s_bounds_view *bounds = (s_bounds_view *)character_vitality_settings_get(actor->character_index);

		if (bounds->upper > 0.0f)
		{
			s_slot_80 *state = (s_slot_80 *)slot;
			real offset = random_real_between(&g_random_seeds->deterministic_seed, __FILE__, __LINE__, 0.0f, bounds->upper - bounds->lower);
			real seconds = bounds->lower + offset * actor->impulse_magnitude;
			state->ticks = (short)real_to_long(seconds * g_game_time_globals->ticks_per_second);
			state->vector = actor->impulse_direction;
			result = true;
		}
	}
	return result;
}

// @retail 0x1b7850
void __stdcall actor_behavior_impulse_tick(long actor_index, s_slot *slot)
{
	s_slot_80 *state = (s_slot_80 *)slot;

	state->ticks--;
}

// Requests the reaction pose and prevents firing. The actor moves along the impulse only if its
// direction has a dot product greater than 0.1 with the actor's forward vector.
// @retail 0x1b7860
void __stdcall actor_behavior_impulse_shake_set_pose(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_slot_80 *state = (s_slot_80 *)slot;

	actor->requested_animation_mode = 0x70000c9;
	if (dot3f(&state->vector, &actor->forward) > 0.1)
	{
		actor->has_direct_movement = true;
		actor->direct_movement_vector = state->vector;
	}
	actor->wants_to_fire = false;
	actor->aiming_mode = 2;
	actor->aiming_direction_type = 0;
}

// Ends the impulse reaction when the timer reaches zero.
// @retail 0x1b7900
short __stdcall actor_behavior_impulse_evaluate(long actor_index, s_slot *slot, bool active)
{
	long result = (long)g_actor_behavior_result_continue;
	s_slot_80 *state = (s_slot_80 *)slot;

	if (state->ticks <= 0)
		result = (long)g_actor_behavior_result_none;
	return result;
}

long g_actor_behavior_impulse_mask = 0x7ff;

// The mask stays zero until g_actor_behavior_impulse_mask is copied in at start-up.
s_slot_handler_2 g_actor_behavior_impulse_reaction =
{
	{
		0x80, 2, 0, -2, 0,
		actor_behavior_impulse_priority, actor_behavior_impulse_evaluate, actor_behavior_impulse_start, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	0, actor_behavior_impulse_tick, actor_behavior_impulse_shake_set_pose
};
static c_slot_mask_initializer actor_impulse_reaction_initialize_mask(g_actor_behavior_impulse_reaction.head.mask, g_actor_behavior_impulse_mask);
