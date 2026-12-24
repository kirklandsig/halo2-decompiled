// @flags /O2 /arch:SSE /Gr
#include "base_definitions.h"
#include "slot_handler.h"

/* slot type 0x80 */

struct s_slot_80
{
	s_slot_header header;
	short ticks;
	byte unknown0e[2];
	vector3f vector;
	byte unknown1c[0x40 - 0x1c];
};

/* the bounds of the actor's tag (character_vitality_settings_get) */
struct s_bounds_view
{
	byte unknown00[0x54];
	real lower;
	real upper;
};

long character_vitality_settings_get(long index);

// Returns priority three if the actor has received an impulse above its reaction threshold.
// @retail 0x1b7740
short __stdcall actor_behavior_impulse_priority(long actor_index)
{
	short result = 0;

	if (actor_get(actor_index)->unknown3b8)
		result = 3;
	return result;
}

static __forceinline long real_to_long(real value);

// Saves the impulse direction and uses its strength to scale a random reaction duration.
// @retail 0x1b7770
bool __stdcall actor_behavior_impulse_start(long actor_index, s_slot *slot)
{
	bool result = false;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->unknown3b8)
	{
		s_bounds_view *bounds = (s_bounds_view *)character_vitality_settings_get(actor->unknown054);

		if (bounds->upper > 0.0f)
		{
			s_slot_80 *state = (s_slot_80 *)slot;
			real offset = random_real_between(&g_random_seeds->unknown0, __FILE__, __LINE__, 0.0f, bounds->upper - bounds->lower);
			real seconds = bounds->lower + offset * actor->unknown3bc;
			state->ticks = (short)real_to_long(seconds * g_game_time_globals->field_2_3);
			state->vector = actor->unknown3c0;
			result = true;
		}
	}
	return result;
}

// Subtracts one tick from the remaining impulse reaction time.
// @retail 0x1b7850
void __stdcall actor_behavior_impulse_tick(long actor_index, s_slot *slot)
{
	s_slot_80 *state = (s_slot_80 *)slot;

	state->ticks--;
}

// Requests the reaction pose, prevents firing and uses the impulse direction if it points ahead.
// @retail 0x1b7860
void __stdcall actor_behavior_impulse_shake_set_pose(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_slot_80 *state = (s_slot_80 *)slot;

	actor->unknown450 = 0x70000c9;
	if (dot3f(&state->vector, &actor->unknown290) > 0.1)
	{
		actor->unknown456 = true;
		actor->unknown458 = state->vector;
	}
	actor->unknown488 = false;
	actor->unknown41c = 2;
	actor->unknown420 = 0;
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

// retail sets mask at start-up (0x377cb0) from the constant at 0x46fb7c
s_slot_handler_2 g_actor_behavior_impulse_reaction =
{
	{
		0x80, 2, 0, -2, 0,
		actor_behavior_impulse_priority, actor_behavior_impulse_evaluate, actor_behavior_impulse_start, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	0, actor_behavior_impulse_tick, actor_behavior_impulse_shake_set_pose
};
static c_slot_mask_initializer initialize_mask_47e7f8(g_actor_behavior_impulse_reaction.head.mask, g_actor_behavior_impulse_mask);
