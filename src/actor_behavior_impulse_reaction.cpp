// @flags /O2 /arch:SSE /Gr
// A blast above the character's impulse threshold briefly puts the actor in a reaction pose.

#include "base_definitions.h"
#include "actor_behavior.h"
#include "actor_behavior_impulse_reaction.h"
#include "character_tag_accessors.h"
#include "x87_round.h"

enum
{
	_animation_mode_impulse_reaction = 0x70000c9
};

#define k_impulse_forward_threshold 0.1

struct s_impulse_reaction_slot
{
	s_slot_header header;
	short remaining_ticks;
	byte unknown0e[2];
	vector3f impulse_direction;
	byte unknown1c[sizeof(s_slot) - 0x1c];
};

CHECK_SIZE(s_impulse_reaction_slot, sizeof(s_slot));

// Gives the reaction high priority when the actor has a pending impulse.
// @retail 0x1b7740
short __stdcall actor_behavior_impulse_priority(long actor_index)
{
	short result = k_actor_priority_none;

	if (actor_get(actor_index)->has_pending_impulse)
		result = k_actor_priority_high;
	return result;
}

// Starts the reaction and saves the impulse direction. Returns false without a pending impulse
// or if the upper time limit is zero or less. Strength scales the random part of the time
// above the lower bound.
// @retail 0x1b7770
bool __stdcall actor_behavior_impulse_start(long actor_index, s_slot *slot)
{
	bool result = false;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->has_pending_impulse)
	{
		s_character_vitality_settings *vitality =
			(s_character_vitality_settings *)character_vitality_settings_get(actor->character_index);

		if (vitality->impulse_time_upper > 0.0f)
		{
			s_impulse_reaction_slot *state = (s_impulse_reaction_slot *)slot;
			real extra_seconds = random_real_between(&g_random_seeds->deterministic_seed, __FILE__, __LINE__,
				0.0f, vitality->impulse_time_upper - vitality->impulse_time_lower);
			real seconds = vitality->impulse_time_lower + extra_seconds * actor->impulse_magnitude;
			state->remaining_ticks = (short)real_to_long(seconds * g_game_time_globals->ticks_per_second);
			state->impulse_direction = actor->impulse_direction;
			result = true;
		}
	}
	return result;
}

// Count down the time left in the reaction pose.
// @retail 0x1b7850
void __stdcall actor_behavior_impulse_tick(long actor_index, s_slot *slot)
{
	s_impulse_reaction_slot *state = (s_impulse_reaction_slot *)slot;

	state->remaining_ticks--;
}

// Requests the reaction pose and clears the firing request. The actor requests movement along the impulse
// only if its direction has a dot product greater than 0.1 with the actor's forward vector.
// @retail 0x1b7860
void __stdcall actor_behavior_impulse_shake_set_pose(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_impulse_reaction_slot *state = (s_impulse_reaction_slot *)slot;

	actor->requested_animation_mode = _animation_mode_impulse_reaction;
	if (dot3f(&state->impulse_direction, &actor->forward) > k_impulse_forward_threshold)
	{
		actor->has_direct_movement = true;
		actor->direct_movement_vector = state->impulse_direction;
	}
	actor->wants_to_fire = false;
	actor->aiming_mode = _actor_aim_requested;
	actor->aiming_direction_type = _actor_direction_path;
}

// Ends the impulse reaction when the timer reaches zero.
// @retail 0x1b7900
short __stdcall actor_behavior_impulse_evaluate(long actor_index, s_slot *slot, bool candidate_slot)
{
	long result = (long)g_actor_behavior_result_continue;
	s_impulse_reaction_slot *state = (s_impulse_reaction_slot *)slot;

	if (state->remaining_ticks <= 0)
		result = (long)g_actor_behavior_result_none;
	return result;
}

long g_actor_behavior_impulse_mask = k_any_alert_on_foot_mask;

s_slot_action_handler g_actor_behavior_impulse_reaction =
{
	{
		_behavior_impulse_reaction, _slot_with_callbacks, 0, k_initial_decision_stamp, 0,
		actor_behavior_impulse_priority, actor_behavior_impulse_evaluate, actor_behavior_impulse_start, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	0, actor_behavior_impulse_tick, actor_behavior_impulse_shake_set_pose
};
static c_slot_mask_initializer actor_impulse_reaction_initialize_mask(g_actor_behavior_impulse_reaction.head.mask,
	g_actor_behavior_impulse_mask);
