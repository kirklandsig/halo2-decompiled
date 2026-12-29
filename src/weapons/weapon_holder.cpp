// @flags /O2 /Ob1 /arch:SSE /Gr
/* Questions about a weapon: whether it is idle, which object shows it, who holds and controls it and where, how far
   its trigger is charged, and whether the next shot of a barrel is due. Each function stands alone. The longest,
   weapon_barrel_shot_is_due, sets the rate of fire. The records before the first function are short views that name
   only the fields read here. */

#include "weapons.h"
#include "object_kinds.h"
#include "base_definitions.h"
#include "globals.h"
#include "weapon_holder.h"
#include "object_queries.h"
#include "object_datum.h"
#include "object_lifecycle.h"
#include "unit_object_type.h"
#include "weapon_definition.h"
#include "bitstream_vectors.h"
#include "items.h"

// The state of one barrel: a view of s_weapon_barrel in weapons.cpp that reads state as an unsigned byte.
// The timer counts ticks spent waiting between shot attempts in a burst. It stops at 127.
// Whole units of shots_due pay for extra shots on a firing tick.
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
	real shots_due;
	byte unknown28[0xc];
};
CHECK_OFFSET(s_weapon_barrel_view, shots_due, 0x24);
CHECK_SIZE(s_weapon_barrel_view, 0x34);

// The state of one trigger. The timer counts down in ticks. The trigger can stay in the same state at zero.
struct s_weapon_trigger_state_view
{
	signed char state;
	byte unknown01;
	short timer;
	byte unknown04[8];
};
CHECK_SIZE(s_weapon_trigger_state_view, 0xc);

// The weapons that a unit carries, by inventory slot, and the slots of those in its two hands, as in s_unit_record.
// In the view below they overlap the triggers, since a record is either a weapon's or its holder's.
struct s_holder_weapon_slots
{
	byte unknown00[6];
	signed char primary_weapon_slot;
	signed char secondary_weapon_slot;
	byte unknown08[4];
	long weapon_object_indices[k_unit_weapon_slot_count];
};

// The record of a weapon or of the unit holding it, since one view serves both. Its start is that of
// s_object_common_datum. object_queries.h only declares s_object, the type that object_try_get returns. The macro
// makes this view the definition of s_object in this file.
#define s_weapon_or_holder_view s_object
struct s_weapon_or_holder_view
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
	s_weapon_barrel_view barrels[k_weapon_barrel_slots];
	union
	{
		s_weapon_trigger_state_view triggers[k_weapon_trigger_slots];
		s_holder_weapon_slots inventory;
	};
	byte unknown228[0x24];
	long gunner_index;
};
#undef s_weapon_or_holder_view

// This view of s_object_header_datum points to s_object so the same lookup serves weapons and holders.
struct s_weapon_or_holder_header
{
	short identifier;
	byte flags;
	byte type;
	byte unknown04[4];
	s_object *object;
};

// The firing settings of one barrel in a weapon tag. A burst is the run of shots until the barrel stops to recover.
// Firing level interpolates between the two rates. Zero disables either burst limit.
struct s_barrel_definition_view
{
	dword : 9;
	dword waits_for_burst_end : 1;
	dword waits_for_recovery_end : 1;
	dword : 21;
	real initial_shots_per_second;
	real final_shots_per_second;
	byte unknown0c[0x10];
	short minimum_burst;
	short maximum_burst;
	byte unknown20[0xcc];
};
CHECK_SIZE(s_barrel_definition_view, 0xec);

// The tag of a weapon or of a unit, for the view of either object above.
// Only a unit's tag supplies passes_weapon_control_to_parent, and only a weapon's the firing settings.
struct s_weapon_or_holder_tag
{
	byte unknown00[0x38];
	long model_tag_index;
	byte unknown3c[0x80];
	dword : 26;
	dword passes_weapon_control_to_parent : 1; // Pass control to the parent unit or its gunner, if present.
	dword : 5;
	byte unknownc0[0x198];
	real battery_delay_scale;
	byte unknown25c[0x6c];
	long trigger_count;
	s_weapon_trigger_definition *triggers;
	long barrel_count;
	s_barrel_definition_view *barrels;
};
CHECK_OFFSET(s_weapon_or_holder_tag, battery_delay_scale, 0x258);
CHECK_OFFSET(s_weapon_or_holder_tag, triggers, 0x2cc);
CHECK_OFFSET(s_weapon_or_holder_tag, barrels, 0x2d4);

#define OBJECT_HEADER(index) (&((s_weapon_or_holder_header *)g_object_headers->data)[(index) & k_object_pool_index_mask])
#define OBJECT_TAG(object) ((s_weapon_or_holder_tag *)g_tag_instances[(object)->tag_index & k_tag_index_mask].bytes)

// Tells whether the weapon is in the idle state with both triggers idle.
// @retail 0x101e80
long weapon_is_idle(long object_index)
{
	s_object *object = OBJECT_HEADER(object_index)->object;
	if (object->triggers[_first_trigger].state != _trigger_idle ||
		object->triggers[_second_trigger].state != _trigger_idle ||
		object->weapon_state != _weapon_state_idle)
		return false;
	return true;
}

// Gets the object that shows the weapon. Uses the parent, if any, when the weapon is hidden,
// pending deletion or has no model.
// @retail 0x101ec0
long weapon_get_visible_object(long object_index)
{
	s_weapon_or_holder_header *header = OBJECT_HEADER(object_index);
	byte flags = header->flags;
	s_object *object = header->object;
	s_weapon_or_holder_tag *tag = OBJECT_TAG(object);
	// The reference separates the weapon tag lookup from the model check to match the original's code.
	s_weapon_or_holder_tag *const &selected = tag;

	if ((flags & k_object_header_pending_deletion) || (object->visibility_flags & (1 << _object_hidden_bit)) ||
		selected->model_tag_index == NONE)
	{
		if (object->parent_index != NONE)
			object_index = object->parent_index;
	}
	return object_index;
}

// Gets the unit that has the weapon in its inventory, or NONE.
// @retail 0x101f20
long weapon_get_inventory_owner(long object_index)
{
	s_object *object = OBJECT_HEADER(object_index)->object;
	long result = NONE;

	if (TEST_FIELD_BIT(object->is_in_inventory))
		result = object->holder_unit_index;
	return result;
}

// Gets the slot of the weapon in the inventory of its holder, or NONE.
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
		long slot = 0;
		do
		{
			if (holder->inventory.weapon_object_indices[slot] == object_index)
			{
				result = slot;
				break;
			}
			slot++;
		}
		while (slot < k_unit_weapon_slot_count);
	}
	return result;
}

// Gets the unit that controls the weapon, or NONE without a unit parent. That is the carrier, or the carrier's
// own parent unit if the carrier's tag passes weapon control on. If that unit has a gunner, the gunner counts.
// The volatile parent read and the separate reference to the ancestor stand to match the original's code.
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
			s_weapon_or_holder_tag *tag = OBJECT_TAG(parent);
			if (!(TEST_FIELD_BIT(tag->passes_weapon_control_to_parent) && parent->parent_index != NONE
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

// Returns the object at this index.
// The lookup also computes the unused header address to match the original's code.
PRIVATE inline s_object *weapon_holder_get_object(long object_index)
{
	s_object *object = ((s_weapon_or_holder_header *)
		((object_index & k_object_pool_index_mask) * sizeof(s_weapon_or_holder_header) + (byte *)g_object_headers->data))->object;
	s_weapon_or_holder_header *local_header = (s_weapon_or_holder_header *)
		((object_index & k_object_pool_index_mask) * sizeof(s_weapon_or_holder_header) + (byte *)g_object_headers->data);

	return object;
}

// Tells whether the barrel's next shot is due this tick and saves up the extra shots of a barrel that fires more
// than one per tick. can_end_burst tells whether the burst may end when no shot is requested.
// must_end_burst tells whether it must end even if another shot is requested.
// @retail 0x102100
bool weapon_barrel_shot_is_due(short barrel_index, long object_index, bool *can_end_burst, bool *must_end_burst)
{
	s_object *object = OBJECT_HEADER(object_index)->object;
	s_weapon_barrel_view *barrel = &object->barrels[barrel_index];
	s_barrel_definition_view *barrel_definition = &OBJECT_TAG(object)->barrels[barrel_index];
	bool shot_due = false;
	bool blocked = false;
	real ticks_per_shot;

	real shots_per_second = (barrel_definition->final_shots_per_second - barrel_definition->initial_shots_per_second)
		* barrel->firing_level + barrel_definition->initial_shots_per_second;
	if (shots_per_second > k_real_epsilon)
		ticks_per_shot = (real)g_game_time_globals->ticks_per_second / shots_per_second;
	else
		ticks_per_shot = 0.0f;

	// Battery depletion can lengthen the interval between shots.
	if (OBJECT_TAG(object)->battery_delay_scale > 0.0f)
		ticks_per_shot = (object->battery_used_fraction * OBJECT_TAG(object)->battery_delay_scale + 1.0f) * ticks_per_shot;

	/* The other barrel can block this shot during its burst, its recovery or both. */
	bool waits_for_burst_end = TEST_FIELD_BIT(barrel_definition->waits_for_burst_end);
	if ((waits_for_burst_end || TEST_FIELD_BIT(barrel_definition->waits_for_recovery_end)) &&
		OBJECT_TAG(object)->barrel_count > 1)
	{
		// With two barrels, the comparison gives 1 for barrel 0 and 0 for barrel 1.
		s_weapon_barrel_view *other = &object->barrels[barrel_index == _weapon_barrel_0];

		if (other->state == _barrel_firing && waits_for_burst_end)
			blocked = true;
		if ((other->state == _barrel_late_recovery || other->state == _barrel_recovering) &&
			TEST_FIELD_BIT(barrel_definition->waits_for_recovery_end))
			blocked = true;
	}

	// The first shot needs no delay. Later shots include the current tick.
	if (!blocked)
	{
		if (!barrel->burst_shot_count || (real)barrel->timer + 1.0f >= ticks_per_shot)
			shot_due = true;
	}

	// A short burst must continue. At the upper limit no further shot is due.
	if (barrel_definition->minimum_burst && barrel->burst_shot_count < barrel_definition->minimum_burst)
	{
		*can_end_burst = false;
		*must_end_burst = false;
	}
	else if (barrel_definition->maximum_burst && barrel->burst_shot_count >= barrel_definition->maximum_burst)
	{
		*can_end_burst = false;
		*must_end_burst = true;
		shot_due = false;
	}
	else
	{
		*can_end_burst = true;
		*must_end_burst = false;
	}

	// A dry fire ends a burst even before it reaches its minimum.
	// The barrel can record a dry fire when it lacks rounds or charge, when boosting blocks the shot
	// or when the barrel is disabled.
	if (barrel->flags & k_barrel_dry_fired)
	{
		shot_due = false;
		*must_end_burst = true;
	}
	else if (shot_due)
	{
		// Recheck the holder and both hands before firing a dual-wielded weapon.
		s_object *weapon = OBJECT_HEADER(object_index)->object;
		if ((weapon->item_flags & k_item_carried_flag) && weapon->holder_unit_index != NONE)
		{
			s_object *holding_unit = weapon_holder_get_object(weapon->holder_unit_index);
			short primary_slot = holding_unit->inventory.primary_weapon_slot;
			long primary_weapon_index = NONE;
			if (primary_slot != NONE)
				primary_weapon_index = holding_unit->inventory.weapon_object_indices[primary_slot];

			// The holder is looked up again for the second hand to match the original's code.
			holding_unit = weapon_holder_get_object(weapon->holder_unit_index);
			short secondary_slot = holding_unit->inventory.secondary_weapon_slot;
			long secondary_weapon_index = NONE;
			if (secondary_slot != NONE)
				secondary_weapon_index = holding_unit->inventory.weapon_object_indices[secondary_slot];

			long other_weapon_index = NONE;
			if (object_index == primary_weapon_index)
				other_weapon_index = secondary_weapon_index;
			if (object_index == secondary_weapon_index)
				other_weapon_index = primary_weapon_index;

			/* Wait if the matching barrel of an identical weapon in the other hand is firing
			   with its timer still at zero. */
			if (other_weapon_index != NONE)
			{
				s_object *other = OBJECT_HEADER(other_weapon_index)->object;
				if (other->tag_index == object->tag_index && other->barrels[barrel_index].state == _barrel_firing &&
					!other->barrels[barrel_index].timer)
					shot_due = false;
			}
		}

		// Above one shot per tick, add the full shots-per-tick rate. weapon_barrel_take_shot
		// spends whole units on extra shots it accepts, even if the battery fails and no projectile fires.
		if (shot_due && 1.0f > ticks_per_shot && ticks_per_shot > k_real_epsilon)
			barrel->shots_due += 1.0f / ticks_per_shot;
	}
	return shot_due;
}

// Gets the fraction of a full charge the trigger has built up, or zero for a trigger that does not charge.
// While charging, the timer counts down in ticks and charge_build_time is in seconds.
// @retail 0x102070
real weapon_trigger_get_charge_fraction(long object_index, short trigger_index)
{
	s_object *object = OBJECT_HEADER(object_index)->object;
	s_weapon_or_holder_tag *tag = OBJECT_TAG(object);
	real result = 0.0f;

	if (tag->trigger_count > trigger_index)
	{
		s_weapon_trigger_state_view *trigger = &object->triggers[trigger_index];
		switch (trigger->state)
		{
		case _trigger_charging:
			result = 1.0f - (real)trigger->timer / tag->triggers[trigger_index].charge_build_time
				* g_game_time_globals->seconds_per_tick;
			break;
		case _trigger_charged:
			result = 1.0f;
			break;
		}
	}
	return result;
}
