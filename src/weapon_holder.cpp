// @flags /O2 /Ob1 /arch:SSE /Gr
/* Questions about a weapon: whether it is idle, who holds and controls it and where, how far its trigger is
   charged, and whether the next shot of a barrel is due. */

#include "weapons.h"
#include "object_kinds.h"
#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "weapon_holder.h"
#include "object_queries.h"

/* A barrel of a weapon. state: 0 idle, 1 firing, 2 recovering, 3 in the last part of the recovery. timer
   counts the ticks since the last shot, and burst_shot_count counts shots in the burst.
   accumulator holds the shots still owed when more than one is due each tick. */
struct s_weapon_barrel_view
{
	signed char timer;
	byte state;
	byte unknown02[2];
	word flags;
	word burst_shot_count;
	byte unknown08[8];
	real firing_level;
	byte unknown14[0x10];
	real accumulator;
	byte unknown28[0xc];
};

/* Trigger states 0, 1 and 2 mean idle, charging and charged. Higher states cover release and targeting.
   The timer counts the ticks left in the state. */
struct s_weapon_trigger_state_view
{
	signed char state;
	byte unknown01;
	short timer;
	byte unknown04[8];
};

/* the four weapons of a unit, and which of them it holds in each hand (or -1) */
struct s_holder_weapon_slots
{
	byte unknown00[6];
	signed char current_weapon_index;
	signed char secondary_weapon_index;
	byte unknown08[4];
	long weapon_indices[4];
};

/* A weapon supplies the barrels and triggers, while a unit supplies the inventory and gunner. */
struct s_object
{
	dword tag_index;
	byte visibility_flags;
	byte unknown05[3];
	byte unknown08[0xc];
	long parent_index;
	byte unknown18[0x114];
	union
	{
		byte item_flags;
		dword is_in_inventory : 1;
	};
	byte unknown130[0x24];
	long holder_unit_index;
	byte unknown158[0x20];
	long weapon_state;
	byte unknown17c[8];
	real battery_used_fraction;
	byte unknown188[0x1c];
	s_weapon_barrel_view barrels[2];
	union
	{
		s_weapon_trigger_state_view triggers[2];
		s_holder_weapon_slots inventory;
	};
	byte unknown228[0x24];
	long gunner_index;
};

struct s_object_header
{
	short identifier;
	byte flags;
	byte type;
	byte unknown04[4];
	s_object *object;
};

struct s_trigger_definition_view
{
	byte unknown00[0x1c];
	real charge_build_time;
	byte unknown20[0x20];
};

/* A barrel in the weapon's definition: start and end are the shots per second at firing levels 0 and 1,
   minimum and maximum the shots of a burst, where 0 means no limit. */
struct s_barrel_definition_view
{
	dword : 9;
	dword waits_for_burst_end : 1;
	dword waits_for_recovery_end : 1;
	dword : 21;
	real start;
	real end;
	byte unknown0c[0x10];
	short minimum;
	short maximum;
	byte unknown20[0xcc];
};

struct s_object_tag
{
	byte unknown00[0x38];
	long model_tag_index;
	byte unknown3c[0x80];
	dword : 26;
	dword inherits_weapon_control : 1;
	dword : 5;
	byte unknownc0[0x198];
	real battery_delay_scale;
	byte unknown25c[0x6c];
	long trigger_count;
	s_trigger_definition_view *triggers;
	long barrel_count;
	s_barrel_definition_view *barrels;
};

#define OBJECT_HEADER(index) (&((s_object_header *)g_object_headers->data)[(index) & 0xffff])
#define OBJECT_TAG(object) ((s_object_tag *)g_tag_instances[(object)->tag_index & 0xffff].data)

// Tells whether the weapon is in the idle state with both triggers idle.
// @retail 0x101e80
long weapon_is_idle(long object_index)
{
	s_object *object = OBJECT_HEADER(object_index)->object;
	if (object->triggers[0].state || object->triggers[1].state || object->weapon_state)
		return false;
	return true;
}

// Gets the object that shows the weapon: the weapon itself, or its parent when it is hidden or has no model.
// @retail 0x101ec0
long weapon_get_visible_object(long object_index)
{
	s_object_header *header = OBJECT_HEADER(object_index);
	byte flags = header->flags;
	s_object *object = header->object;
	s_object_tag *tag = OBJECT_TAG(object);
	s_object_tag *const &selected = tag;

	if ((flags & 0x10) || (object->visibility_flags & 1) || selected->model_tag_index == NONE)
	{
		if (object->parent_index != NONE)
			object_index = object->parent_index;
	}
	return object_index;
}

// Gets the unit that has the weapon in its inventory, or -1.
// @retail 0x101f20
long weapon_get_inventory_owner(long object_index)
{
	s_object *object = OBJECT_HEADER(object_index)->object;
	long result = NONE;

	if (TEST_FIELD_BIT(object->is_in_inventory))
		result = object->holder_unit_index;
	return result;
}

// Gets the slot of the weapon in the inventory of its holder, or -1.
// @retail 0x101f50
long weapon_get_inventory_slot(long object_index)
{
	s_object *object = OBJECT_HEADER(object_index)->object;
	long holder_unit_index = NONE;

	if (TEST_FIELD_BIT(object->is_in_inventory))
		holder_unit_index = object->holder_unit_index;

	long result = NONE;
	if (holder_unit_index != NONE)
	{
		s_object *holder = OBJECT_HEADER(holder_unit_index)->object;
		long i = 0;
		do
		{
			if (holder->inventory.weapon_indices[i] == object_index)
			{
				result = i;
				break;
			}
			i++;
		}
		while (i < 4);
	}
	return result;
}

// Gets the unit that controls the weapon, or -1: the gunner of the unit that carries it, or that unit itself.
// If the carrier passes the control on, the unit that it is attached to takes its place. The volatile read
// and the reference are written this way to match the original's code.
// @retail 0x101fb0
long weapon_find_operating_unit(long object_index)
{
	s_object *object = OBJECT_HEADER(object_index)->object;
	long parent_index = object->parent_index;
	long result = NONE;

	if (parent_index != NONE)
	{
		s_object *parent = object_try_get(parent_index, k_object_unit_mask);
		if (parent)
		{
			s_object_tag *tag = OBJECT_TAG(parent);
			if (!(TEST_FIELD_BIT(tag->inherits_weapon_control) && parent->parent_index != NONE
				&& ((1 << OBJECT_HEADER(parent->parent_index)->type) & k_object_unit_mask)))
			{
				result = parent->gunner_index;
				if (result == NONE)
					result = parent_index;
			}
			else
			{
				parent_index = ((volatile s_object *)parent)->parent_index;
				s_object *ancestor = OBJECT_HEADER(parent_index)->object;
				s_object *const &selected = ancestor;
				result = selected->gunner_index;
				if (result == NONE)
					result = parent_index;
			}
		}
	}
	return result;
}

/* Gets an object. The header's address, which nothing uses, is worked out to match the original's code. */
PRIVATE inline s_object *weapon_holder_get_object(long object_index)
{
	s_object *object = ((s_object_header *)((object_index & 0xffff) * sizeof(s_object_header) + (byte *)g_object_headers->data))->object;
	s_object_header *local_header = (s_object_header *)((object_index & 0xffff) * sizeof(s_object_header) + (byte *)g_object_headers->data);

	return object;
}

// Tests whether the barrel can fire again. Battery depletion can lengthen the interval between shots.
// can_end_burst allows the burst to end when the trigger is released. must_end_burst forces it to end at the maximum
// shot count or after a dry fire (bit 6), even if the trigger is still held.
// @retail 0x102100
bool weapon_barrel_shot_is_due(short barrel_index, long object_index, bool *can_end_burst, bool *must_end_burst)
{
	s_object *object = OBJECT_HEADER(object_index)->object;
	s_weapon_barrel_view *barrel = &object->barrels[barrel_index];
	s_barrel_definition_view *barrel_definition = &OBJECT_TAG(object)->barrels[barrel_index];
	bool result = false;
	bool blocked = false;
	real ticks_per_shot;

	real shots_per_second = (barrel_definition->end - barrel_definition->start) * barrel->firing_level + barrel_definition->start;
	if (shots_per_second > 0.0001f)
		ticks_per_shot = (real)g_game_time_globals->ticks_per_second / shots_per_second;
	else
		ticks_per_shot = 0.0f;

	if (OBJECT_TAG(object)->battery_delay_scale > 0.0f)
		ticks_per_shot = (object->battery_used_fraction * OBJECT_TAG(object)->battery_delay_scale + 1.0f) * ticks_per_shot;

	/* The other barrel can block this shot during its burst, its recovery or both. */
	bool waits_for_burst_end = TEST_FIELD_BIT(barrel_definition->waits_for_burst_end);
	if ((waits_for_burst_end || TEST_FIELD_BIT(barrel_definition->waits_for_recovery_end)) && OBJECT_TAG(object)->barrel_count > 1)
	{
		s_weapon_barrel_view *other = &object->barrels[barrel_index == 0];

		if (other->state == 1 && waits_for_burst_end)
			blocked = true;
		if ((other->state == 3 || other->state == 2) && TEST_FIELD_BIT(barrel_definition->waits_for_recovery_end))
			blocked = true;
	}

	if (!blocked)
	{
		if (!barrel->burst_shot_count || (real)barrel->timer + 1.0f >= ticks_per_shot)
			result = true;
	}

	if (barrel_definition->minimum && barrel->burst_shot_count < barrel_definition->minimum)
	{
		*can_end_burst = false;
		*must_end_burst = false;
	}
	else if (barrel_definition->maximum && barrel->burst_shot_count >= barrel_definition->maximum)
	{
		*can_end_burst = false;
		*must_end_burst = true;
		result = false;
	}
	else
	{
		*can_end_burst = true;
		*must_end_burst = false;
	}

	if (barrel->flags & 0x40)
	{
		result = false;
		*must_end_burst = true;
	}
	else if (result)
	{
		s_object *weapon = OBJECT_HEADER(object_index)->object;
		if ((weapon->item_flags & 1) && weapon->holder_unit_index != NONE)
		{
			s_object *holding_unit = weapon_holder_get_object(weapon->holder_unit_index);
			short first = holding_unit->inventory.current_weapon_index;
			long first_index = NONE;
			if (first != NONE)
				first_index = holding_unit->inventory.weapon_indices[first];

			holding_unit = weapon_holder_get_object(weapon->holder_unit_index);
			short second = holding_unit->inventory.secondary_weapon_index;
			long second_index = NONE;
			if (second != NONE)
				second_index = holding_unit->inventory.weapon_indices[second];

			long other_index = NONE;
			if (object_index == first_index)
				other_index = second_index;
			if (object_index == second_index)
				other_index = first_index;

			/* Wait if the matching barrel of an identical weapon in the other hand is firing
			   with its timer still at zero. */
			if (other_index != NONE)
			{
				s_object *other = OBJECT_HEADER(other_index)->object;
				if (other->tag_index == object->tag_index && other->barrels[barrel_index].state == _barrel_firing && !other->barrels[barrel_index].timer)
					result = false;
			}
		}

		if (result && 1.0f > ticks_per_shot && ticks_per_shot > 0.0001f)
			barrel->accumulator += 1.0f / ticks_per_shot;
	}
	return result;
}

// Gets how far a trigger is charged, from 0 to 1.
// @retail 0x102070
real weapon_trigger_get_charge_fraction(long object_index, short trigger_index)
{
	s_object *object = OBJECT_HEADER(object_index)->object;
	s_object_tag *tag = OBJECT_TAG(object);
	real result = 0.0f;

	if (tag->trigger_count > trigger_index)
	{
		s_weapon_trigger_state_view *trigger = &object->triggers[trigger_index];
		switch (trigger->state)
		{
		case _trigger_charging:
			result = 1.0f - (real)trigger->timer / tag->triggers[trigger_index].charge_build_time * g_game_time_globals->seconds_per_tick;
			break;
		case _trigger_charged:
			result = 1.0f;
			break;
		}
	}
	return result;
}
