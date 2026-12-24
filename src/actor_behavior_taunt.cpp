// @flags /O2 /arch:SSE /Gr
/* The taunt (behavior 0x79), which an actor performs once enough damage has added up since its last one, and
   the trigger that picks the weapon slot a unit uses against its target (0x7b). */

#include "base_definitions.h"
#include "slot_handler.h"
#include "ai_object_iterators.h"
#include "props.h"
#include "object_markers.h"

/* What the taunt keeps in its slot: the ticks left. */
struct s_slot_79_state
{
	s_slot_header header;
	short timer;
	byte unknown0e[0x40 - 0xe];
};

/* The taunt settings of a character, as character_taunt_settings_get returns them: the damage it takes and
   the seconds a taunt lasts. Zero stands for the default. */
struct s_character_79_view
{
	byte unknown0[4];
	real threshold;
	real duration;
};

/* the field of an actor that the taunt uses */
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
short __stdcall actor_behavior_choose_weapon_trigger(long actor_index, s_slot *slot);
s_slot_handler_0 g_actor_behavior_choose_weapon = {0x7b, 0, 0x7ff, -2, 0, actor_behavior_choose_weapon_trigger};
bool prop_has_strong_actor(long node_index);
void *actor_get_character_weapon_settings(long actor_index, long key);
short actor_behavior_find_level(long owner_index, short type);
bool actor_is_blast_area_safe(long actor_index, point3f const *point, real enemy_radius, real friendly_radius, short *count_out);

// Picks one of three weapon slots for the unit, by the target's distance and strength, unless the actor is in
// combat state 2. A slot counts when the unit has its marker and the character has settings for its weapon.
// For slot 2 the weapon in slot 1 is looked up, as in the original.
// @retail 0x257320
short __stdcall actor_behavior_choose_weapon_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	if (actor->prop_index != NONE && *(short *)((byte *)actor + 0x6fe) != 2)
	{
		byte *unit = (byte *)object_get(actor->unit_index);
		s_prop_datum *target = prop_ref_get(actor->prop_index);
		s_actor_object_observation *target_state = prop_state_get_from_ref(target);
		byte *first_settings = NULL;
		byte *third_settings = NULL;
		byte *second_settings = NULL;
		short current_slot = *(char *)(unit + 0x212);
		bool is_strong_target = target_state->vehicle_index != NONE || prop_has_strong_actor(actor->prop_index);
		point3f const *target_position = &target_state->position;
		real x_offset = target_position->x - actor->position.x;
		real y_offset = target_position->y - actor->position.y;
		real horizontal_distance = (real)sqrt(y_offset * y_offset + x_offset * x_offset);
		s_object_marker marker;
		long weapon_index = *(long *)((byte *)object_get(actor->unit_index) + 0x218);
		if (weapon_index != NONE && object_find_markers(actor->unit_index, 0xb000683, &marker, 1, false) > 0)
			first_settings = (byte *)actor_get_character_weapon_settings(actor_index, object_get(weapon_index)->tag_index);
		long third_weapon_index = *(long *)((byte *)object_get(actor->unit_index) + 0x21c);
		if (third_weapon_index != NONE && object_find_markers(actor->unit_index, 0xf000684, &marker, 1, false) > 0)
			third_settings = (byte *)actor_get_character_weapon_settings(actor_index, object_get(third_weapon_index)->tag_index);
		weapon_index = *(long *)((byte *)object_get(actor->unit_index) + 0x21c);
		if (weapon_index != NONE && object_find_markers(actor->unit_index, 0xe000685, &marker, 1, false) > 0)
			second_settings = (byte *)actor_get_character_weapon_settings(actor_index, object_get(weapon_index)->tag_index);
		long chosen_slot;
		if (first_settings && ((is_strong_target && (!second_settings || *(real *)(second_settings + 0x10) > horizontal_distance ||
			(current_slot == 0 && *(real *)(second_settings + 0x10) * 1.5f > horizontal_distance))) ||
			(!third_settings && (!second_settings || *(real *)(second_settings + 0x10) > target->distance))))
		{
			chosen_slot = 0;
		}
		else if (second_settings && (horizontal_distance >= *(real *)(second_settings + 0x10) &&
			(actor_behavior_find_level(actor_index, 0x1e) != NONE || is_strong_target) || !third_settings))
		{
			chosen_slot = 1;
		}
		else if (third_settings)
		{
			chosen_slot = 2;
			if (second_settings)
			{
				short enemy_count = 0;
				/* more than three enemies close to the target and no ally near it */
				if (actor_is_blast_area_safe(actor_index, target_position, 2.5f, 3.f, &enemy_count) && enemy_count > 3)
					chosen_slot = 1;
			}
		}
		else
		{
			goto done;
		}
		/* the weapon slots that the unit is to change to, primary and secondary */
		unit[0x216] = (byte)chosen_slot;
		unit[0x217] = 0xff;
	}
done:
	return g_actor_behavior_choose_weapon_done;
}

// Priority 3 when the unit is free to act and the damage since the last taunt is over the character's limit,
// 0.35 by default.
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

// Resets the damage and sets how long the actor taunts, five seconds unless its character says otherwise.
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

// Has the unit play its melee flurry (request 0x34) again and again until the time is up. One in progress is
// played to its end.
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
