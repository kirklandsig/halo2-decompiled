// @flags /O2 /arch:SSE /Gr
/* ACTOR_BEHAVIOR_TAUNT.CPP: slot handler 0x79 (handler at g_actor_behavior_taunt) */

#include "base_definitions.h"
#include "slot_handler.h"
#include "ai_object_iterators.h"
#include "props.h"
#include "object_markers.h"

/* the slot state of handler 0x79 */
struct s_slot_79_state
{
	s_slot_header header;
	short timer;
	byte unknown0e[0x40 - 0xe];
};

/* what character_taunt_settings_get returns for the actor's character */
struct s_character_79_view
{
	byte unknown0[4];
	real threshold;
	real duration;
};

/* the actor's value at +0x318 */
struct s_actor_79_view
{
	byte unknown000[0x318];
	real damage_since_taunt;
};

short g_actor_behavior_taunt_done = -1;
short g_actor_behavior_taunt_continue = -2;

long character_taunt_settings_get(long index);
bool unit_animation_get_current_names(long object_index, long *first, long *second);
bool unit_request_by_type(long unit_index, long type);

short __stdcall actor_behavior_taunt_priority(long actor_index);
short __stdcall actor_behavior_taunt_evaluate(long actor_index, s_slot *slot, bool active);
bool __stdcall actor_behavior_taunt_start(long actor_index, s_slot *slot);

s_slot_handler_2 g_actor_behavior_taunt =
{
	{
		0x79, 2, NONE, -2, 0,
		actor_behavior_taunt_priority, actor_behavior_taunt_evaluate, actor_behavior_taunt_start, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	0, 0, slot_proc_nothing
};

short g_actor_behavior_choose_weapon_done = -1;
short __stdcall actor_behavior_choose_weapon_trigger(long arg_0, s_slot *arg_1);
s_slot_handler_0 g_actor_behavior_choose_weapon = {0x7b, 0, 0x7ff, -2, 0, actor_behavior_choose_weapon_trigger};
bool prop_has_strong_actor(long arg_0);
void *actor_get_character_weapon_settings(long actor_index, long key);
short actor_behavior_find_level(long owner_index, short type);
bool actor_is_blast_area_safe(long actor_index, point3f const *point, real enemy_radius, real friendly_radius, short *count_out);

// Picks which of three weapon choices the unit uses, by the target's range and state.
// @retail 0x257320
short __stdcall actor_behavior_choose_weapon_trigger(long arg_0, s_slot *arg_1)
{
	s_actor_view *local_0 = actor_get(arg_0);
	if (local_0->prop_index != NONE && *(short *)((byte *)local_0 + 0x6fe) != 2)
	{
		byte *local_1 = (byte *)object_get(local_0->unit_index);
		s_prop_datum *local_2 = prop_ref_get(local_0->prop_index);
		s_actor_object_observation *local_3 = prop_state_get_from_ref(local_2);
		byte *local_4 = NULL;
		byte *local_5 = NULL;
		byte *local_6 = NULL;
		short local_7 = *(char *)(local_1 + 0x212);
		bool local_8 = local_3->vehicle_index != NONE || prop_has_strong_actor(local_0->prop_index);
		point3f const *local_12 = &local_3->position;
		real local_9 = local_12->x - local_0->position.x;
		real local_10 = local_12->y - local_0->position.y;
		real local_11 = (real)sqrt(local_10 * local_10 + local_9 * local_9);
		s_object_marker local_13;
		long local_14 = *(long *)((byte *)object_get(local_0->unit_index) + 0x218);
		if (local_14 != NONE && object_find_markers(local_0->unit_index, 0xb000683, &local_13, 1, false) > 0)
			local_4 = (byte *)actor_get_character_weapon_settings(arg_0, object_get(local_14)->tag_index);
		long local_17 = *(long *)((byte *)object_get(local_0->unit_index) + 0x21c);
		if (local_17 != NONE && object_find_markers(local_0->unit_index, 0xf000684, &local_13, 1, false) > 0)
			local_5 = (byte *)actor_get_character_weapon_settings(arg_0, object_get(local_17)->tag_index);
		local_14 = *(long *)((byte *)object_get(local_0->unit_index) + 0x21c);
		if (local_14 != NONE && object_find_markers(local_0->unit_index, 0xe000685, &local_13, 1, false) > 0)
			local_6 = (byte *)actor_get_character_weapon_settings(arg_0, object_get(local_14)->tag_index);
		long local_15;
		if (local_4 && ((local_8 && (!local_6 || *(real *)(local_6 + 0x10) > local_11 ||
			(local_7 == 0 && *(real *)(local_6 + 0x10) * 1.5f > local_11))) ||
			(!local_5 && (!local_6 || *(real *)(local_6 + 0x10) > local_2->distance))))
		{
			local_15 = 0;
		}
		else if (local_6 && (local_11 >= *(real *)(local_6 + 0x10) &&
			(actor_behavior_find_level(arg_0, 0x1e) != NONE || local_8) || !local_5))
		{
			local_15 = 1;
		}
		else if (local_5)
		{
			local_15 = 2;
			if (local_6)
			{
				short local_16 = 0;
				if (actor_is_blast_area_safe(arg_0, local_12, 2.5f, 3.f, &local_16) && local_16 > 3)
					local_15 = 1;
			}
		}
		else
		{
			goto done;
		}
		local_1[0x216] = (byte)local_15;
		local_1[0x217] = 0xff;
	}
done:
	return g_actor_behavior_choose_weapon_done;
}

// Rates the behavior: 3 when the unit is free to act and the actor's value is over its character's limit.
// @retail 0x257160
short __stdcall actor_behavior_taunt_priority(long actor_index)
{
	short result = 0;
	s_actor_view *actor = actor_get(actor_index);
	long unit_index = actor->unit_index;

	if (!unit_animation_blocks_new_action(unit_index) && !actor->is_airborne)
	{
		s_character_79_view *character = (s_character_79_view *)character_taunt_settings_get(actor->character_index);

		if (character)
		{
			real threshold = 0.35f;
			if (character->threshold > 0.f)
			{
				threshold = character->threshold;
			}

			if (((s_actor_79_view *)actor)->damage_since_taunt > threshold)
			{
				result = 3;
			}
		}
	}
	return result;
}

// Clears the actor's value and sets how long it taunts, five seconds unless its character says otherwise.
// @retail 0x2571e0
bool __stdcall actor_behavior_taunt_start(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_slot_79_state *state = (s_slot_79_state *)slot;
	s_character_79_view *character = (s_character_79_view *)character_taunt_settings_get(actor->character_index);

	if (character)
	{
		((s_actor_79_view *)actor)->damage_since_taunt = 0.f;
		if (character->duration > 0.f)
		{
			state->timer = (short)real_to_long(g_game_time_globals->ticks_per_second * character->duration);
			return true;
		}

		state->timer = (short)real_to_long(g_game_time_globals->ticks_per_second * 5.f);
	}
	return true;
}

// Has the unit play its taunt again and again until the time is up.
// @retail 0x257290
short __stdcall actor_behavior_taunt_evaluate(long actor_index, s_slot *slot, bool active)
{
	short result = g_actor_behavior_taunt_continue;
	s_actor_view *actor = actor_get(actor_index);
	s_slot_79_state *state = (s_slot_79_state *)slot;
	long first;
	long second;

	if (unit_animation_get_current_names(actor->unit_index, &first, &second))
	{
		if (state->timer > 0)
		{
			state->timer--;
		}

		if (second != 0xc0006b3)
		{
			if (state->timer <= 0)
			{
				return g_actor_behavior_taunt_done;
			}
			unit_request_by_type(actor->unit_index, 0x34);
		}
	}
	return result;
}
