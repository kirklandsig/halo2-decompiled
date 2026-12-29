// @flags /O2 /Ob1 /arch:SSE /Gr
/* Visits a unit's riders and reads or changes individual parts of its state.
   Start with unit_rider_iterator_begin at the end of the file, then follow unit_rider_iterator_next.
   The other functions cover aim, assignments received in unit updates, weapon ammunition,
   animation sounds, boost strength and how recently the other hand fired or failed to fire. */

#include "object_kinds.h"
#include "object_datum.h"
#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "unit_accessors.h"
#include "unit_object_type.h"
#include "unit_animation_access.h"

/* The fields of a unit's or a weapon's definition that this file reads. */
struct s_unit_or_weapon_tag_view
{
	byte unknown00[0x1d4];
	real boost_rise_time;
	byte unknown1d8[4];
	real boost_fall_time;
	byte unknown1e0[0x2c0 - 0x1e0];
	long magazine_count;
	struct s_object_magazine *magazines;
};

/* Of a weapon: how many rounds can be loaded, and how many carried besides */
struct s_object_magazine
{
	byte unknown00[0xa];
	short maximum_loaded_rounds;
	short maximum_reserve_rounds;
};

// This view extends s_object_common_datum with the unit and weapon fields used below.
struct s_unit_or_weapon_view
{
	long definition_index;
	dword unknown04 : 26;
	dword is_variant_child : 1;
	dword unknown04b : 5;
	byte unknown08[4];
	long next_sibling_index;
	long first_child_index;
	long parent_index;
	byte unknown18[0xaa - 0x18];
	byte type;
	byte unknownab[0x15c - 0xab];
	vector3f desired_aim_direction;
	vector3f aim_direction;
	byte unknown174[0x180 - 0x174];
	union
	{
		vector3f desired_look_direction;
		struct
		{
			real heat;
			real battery_used_fraction;
			real charged_output_fraction;
		};
	};
	byte unknown18c[0x1fa - 0x18c];
	byte primary_fire_ticks;
	byte secondary_fire_ticks;
	short parent_seat_index;
	byte unknown1fe[0x212 - 0x1fe];
	char current_weapon_slot;
	byte unknown213[5];
	long weapon_object_indices[k_unit_weapon_slot_count];
	byte unknown228[0x22a - 0x228];
	short reserve_round_count;
	short loaded_round_count;
	byte unknown22e[0x2a0 - 0x22e];
	long replicated_parent_index;
	short replicated_seat_index;
	byte unknown2a6[2];
	long replicated_player_index;
	long replicated_actor_slot;
	byte unknown2b0[0x334 - 0x2b0];
	real boost_cycle_time;
	real boost_cooldown_time;
	byte unknown33c[2];
	short animation_control_offset;
};

CHECK_OFFSET(s_unit_or_weapon_view, weapon_object_indices, 0x218);
CHECK_OFFSET(s_unit_or_weapon_view, reserve_round_count, 0x22a);

// The common object pointer also addresses the unit or weapon fields that follow it.
#define OBJECT_FROM_INDEX(index) ((s_unit_or_weapon_view *)OBJECT_DATUM_AT(index))
#define TAG_FROM_OBJECT(object) ((s_unit_or_weapon_tag_view *)g_tag_instances[(object)->definition_index & k_tag_index_mask].bytes)

/* Advances to the next rider and returns true when the iterator holds its index, parent and seat.
   Visits bipeds and vehicles attached to the root unit first, then those attached to each unit
   that the root's model variant created. Returns false at the end. */
// @retail 0xd0690
bool unit_rider_iterator_next(s_object_child_iterator *iterator)
{
	bool result = false;

	// The root's own riders come first.
	if (iterator->root == iterator->current)
	{
		while (iterator->next != NONE)
		{
			long index = iterator->next;
			s_unit_or_weapon_view *child = OBJECT_FROM_INDEX(index);
			iterator->next = child->next_sibling_index;
			if ((1 << child->type) & k_object_unit_mask)
			{
				result = true;
				iterator->child_index = index;
				iterator->parent_seat_index = child->parent_seat_index;
				iterator->parent_index = child->parent_index;
				break;
			}
		}
		if (!result)
		{
			// A second pass finds units supplied by the model variant.
			long index = OBJECT_FROM_INDEX(iterator->root)->first_child_index;
			while (index != NONE)
			{
				s_unit_or_weapon_view *child = OBJECT_FROM_INDEX(index);
				if ((1 << child->type) & k_object_unit_mask)
				{
					if (TEST_FIELD_BIT(child->is_variant_child))
						break;
				}
				index = child->next_sibling_index;
			}
			iterator->current = index;
			if (index != NONE)
				iterator->next = OBJECT_FROM_INDEX(index)->first_child_index;
		}
	}

	// Each of those units can carry riders of its own.
	if (iterator->root != iterator->current)
	{
		while (iterator->current != NONE)
		{
			while (iterator->next != NONE)
			{
				long index = iterator->next;
				s_unit_or_weapon_view *child = OBJECT_FROM_INDEX(index);
				iterator->next = child->next_sibling_index;
				if ((1 << child->type) & k_object_unit_mask)
				{
					result = true;
					iterator->child_index = index;
					iterator->parent_seat_index = child->parent_seat_index;
					iterator->parent_index = child->parent_index;
					break;
				}
			}
			if (result)
				break;
			long index = OBJECT_FROM_INDEX(iterator->current)->next_sibling_index;
			while (index != NONE)
			{
				s_unit_or_weapon_view *child = OBJECT_FROM_INDEX(index);
				if ((1 << child->type) & k_object_unit_mask)
				{
					if (TEST_FIELD_BIT(child->is_variant_child))
						break;
				}
				index = child->next_sibling_index;
			}
			iterator->current = index;
			if (index != NONE)
				iterator->next = OBJECT_FROM_INDEX(index)->first_child_index;
		}
	}

	return result;
}

// Sets the desired aim and look of a unit to the same direction.
// @retail 0xd0930
void unit_set_aim_and_look(long object_index, vector3f *direction)
{
	s_unit_or_weapon_view *object = OBJECT_FROM_INDEX(object_index);

	object->desired_aim_direction = *direction;
	object->desired_look_direction = *direction;
}

// Clears the last parent, seat, player and actor slot received in unit updates.
// @retail 0xd0980
void __stdcall unit_clear_replicated_assignments(long object_index)
{
	s_unit_or_weapon_view *object = OBJECT_FROM_INDEX(object_index);

	object->replicated_parent_index = NONE;
	object->replicated_seat_index = NONE;
	object->replicated_player_index = NONE;
	object->replicated_actor_slot = NONE;
}

// Sets the ammunition of a unit's weapon. Stores the fraction of the battery used without clamping it.
// If the weapon has a magazine, clamps the loaded and reserve round counts to their respective
// limits in the first magazine, with zero as the minimum for each.
// @retail 0xd0b70
void unit_update_weapon_ammunition(long object_index, long loaded_rounds, long reserve_rounds, real battery_used, long slot)
{
	s_unit_or_weapon_view *object = OBJECT_FROM_INDEX(object_index);
	long weapon_index = object->weapon_object_indices[slot];

	if (weapon_index != NONE)
	{
		s_unit_or_weapon_view *weapon = OBJECT_FROM_INDEX(weapon_index);
		s_unit_or_weapon_tag_view *tag = TAG_FROM_OBJECT(weapon);

		weapon->battery_used_fraction = battery_used;
		if (tag->magazine_count > 0)
		{
			s_object_magazine *magazine = tag->magazines;

			weapon->loaded_round_count = (short)(loaded_rounds < 0 ? 0 :
				loaded_rounds > magazine->maximum_loaded_rounds ? magazine->maximum_loaded_rounds : loaded_rounds);
			weapon->reserve_round_count = (short)(reserve_rounds < 0 ? 0 :
				reserve_rounds > magazine->maximum_reserve_rounds ? magazine->maximum_reserve_rounds : reserve_rounds);
		}
	}
}

// Clears the sound tag from the unit's animation control if it matches the given tag.
// Called when that sound stops.
// @retail 0xd0dc0
void unit_animation_clear_sound_trigger(long object_index, long sound_tag_index)
{
	s_unit_or_weapon_view *object = OBJECT_FROM_INDEX(object_index);
	s_unit_animation_periodic_layer *layer = &((s_unit_animation_control *)((byte *)object +
		object->animation_control_offset))->periodic_layer;

	if (layer->sound_tag_index == sound_tag_index)
		layer->sound_tag_index = NONE;
}

// Returns the unit's current boost fraction. It rises from 0 to 1 over the rise time.
// boost_cycle_time counts up during the boost, then down through recovery and cooldown.
// boost_cooldown_time stays zero during the boost. During recovery the fraction falls with
// the time remaining above boost_cooldown_time. It reaches zero when only the cooldown remains.
// @retail 0xd1210
real unit_get_boost_fraction(long object_index)
{
	s_unit_or_weapon_view *object = OBJECT_FROM_INDEX(object_index);

	if (object->boost_cycle_time > 0.0f)
	{
		s_unit_or_weapon_tag_view *tag = TAG_FROM_OBJECT(object);

		if (object->boost_cooldown_time == 0.0f)
		{
			if (tag->boost_rise_time > object->boost_cycle_time)
				return object->boost_cycle_time / tag->boost_rise_time;
			return 1.0f;
		}
		if (object->boost_cycle_time > object->boost_cooldown_time)
			return (object->boost_cycle_time - object->boost_cooldown_time) / tag->boost_fall_time;
	}
	return 0.0f;
}

/* The firing blend falls by one in 0.3 seconds. */
#define k_unit_barrel_blend_rate (10.0f / 3.0f)

// Returns the weight of the weapon's alternate spread and damage settings. It is 1 just after
// the other hand fires or fails to fire and falls to 0 in 0.3 seconds. The weapon in the current
// slot uses the second hand's timer. Any other weapon uses the first hand's timer.
// Returns 1 without a unit or weapon.
// @retail 0xd1490
real unit_weapon_get_barrel_blend(long object_index, long weapon_index)
{
	real result = 1.0f;

	if (object_index != NONE && weapon_index != NONE)
	{
		s_unit_or_weapon_view *object = OBJECT_FROM_INDEX(object_index);
		short slot = object->current_weapon_slot;
		long current_weapon_object_index = NONE;
		byte counter;

		if (slot != NONE)
			current_weapon_object_index = object->weapon_object_indices[slot];
		if (current_weapon_object_index == weapon_index)
		{
			counter = object->secondary_fire_ticks;
			if (counter > 0)
			{
				real value = (real)counter * g_game_time_globals->seconds_per_tick * k_unit_barrel_blend_rate;
				if (0.0f > value)
					result = 0.0f;
				else if (value > 1.0f)
					result = 1.0f;
				else
					result = value;
			}
			else
				result = 0.0f;
			return result;
		}
		counter = object->primary_fire_ticks;
		if (counter > 0)
		{
			real value = (real)counter * g_game_time_globals->seconds_per_tick * k_unit_barrel_blend_rate;
			if (0.0f > value)
				result = 0.0f;
			else if (value > 1.0f)
				result = 1.0f;
			else
				result = value;
		}
		else
			result = 0.0f;
	}
	return result;
}

// Starts the rider walk at the given unit, climbing while the current object is a variant child and
// its parent is a biped or vehicle.
// @retail 0xd0620
void unit_rider_iterator_begin(s_object_child_iterator *iterator, long object_index)
{
	s_unit_or_weapon_view *object = OBJECT_FROM_INDEX(object_index);
	bool done = false;

	while (!done)
	{
		if (object->parent_index != NONE && TEST_FIELD_BIT(object->is_variant_child) &&
			((1 << OBJECT_FROM_INDEX(object->parent_index)->type) & k_object_unit_mask))
		{
			object_index = object->parent_index;
			object = OBJECT_FROM_INDEX(object_index);
		}
		else
			done = true;
	}

	iterator->root = object_index;
	iterator->current = object_index;
	iterator->next = object->first_child_index;
}
