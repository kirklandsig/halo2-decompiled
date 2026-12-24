// @flags /O2 /Ob1 /arch:SSE /Gr
/* Questions about a weapon: whether it is idle, who holds and controls it and where, how far its trigger is
   charged, and whether the next shot of a barrel is due. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"

/* A barrel of a weapon. state: 0 idle, 1 firing, 2 recovering, 3 in the last part of the recovery. timer
   counts the ticks since the last shot, time the shots of the burst, and rate is the firing level from 0 to 1.
   accumulator holds the shots still owed when more than one is due each tick. */
struct s_object_link
{
	signed char timer;
	byte state;
	byte unknown02[2];
	word flags;
	word time;
	byte unknown08[8];
	real rate;
	byte unknown14[0x10];
	real accumulator;
	byte unknown28[0xc];
};

/* Trigger states 0, 1 and 2 mean idle, charging and charged. Higher states cover release and targeting.
   The value counts the ticks left in the state. */
struct s_object_slot
{
	signed char state;
	byte unknown01;
	short value;
	byte unknown04[8];
};

/* the four weapons of a unit, and which of them it holds in each hand (or -1) */
struct s_object_attachments
{
	byte unknown00[6];
	signed char first;
	signed char second;
	byte unknown08[4];
	long objects[4];
};

/* A weapon or a unit. The barrels, triggers and heat are those of a weapon, whose child_index is the unit
   that has it in its inventory. The attachments and gunner_index are those of a unit. */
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
	long child_index;
	byte unknown158[0x20];
	long weapon_state;
	byte unknown17c[8];
	real heat;
	byte unknown188[0x1c];
	s_object_link links[2];
	union
	{
		s_object_slot slots[2];
		s_object_attachments attachments;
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

struct s_tag_slot
{
	byte unknown00[0x1c];
	real duration;
	byte unknown20[0x20];
};

/* A barrel in the weapon's definition: start and end are the shots per second at firing levels 0 and 1,
   minimum and maximum the shots of a burst, where 0 means no limit. */
struct s_tag_link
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
	real heat_delay_scale;
	byte unknown25c[0x6c];
	long slot_count;
	s_tag_slot *slots;
	long link_count;
	s_tag_link *links;
};

#define OBJECT_HEADER(index) (&((s_object_header *)g_object_headers->data)[(index) & 0xffff])
#define OBJECT_TAG(object) ((s_object_tag *)g_tag_instances[(object)->tag_index & 0xffff].data)

// Tells whether the weapon is in the idle state with both triggers idle.
// @retail 0x101e80
long weapon_is_idle(long object_index)
{
	s_object *object = OBJECT_HEADER(object_index)->object;
	if (object->slots[0].state || object->slots[1].state || object->weapon_state)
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
		result = object->child_index;
	return result;
}

// Gets the slot of the weapon in the inventory of its holder, or -1.
// @retail 0x101f50
long weapon_get_inventory_slot(long object_index)
{
	s_object *object = OBJECT_HEADER(object_index)->object;
	long child_index = NONE;

	if (TEST_FIELD_BIT(object->is_in_inventory))
		child_index = object->child_index;

	long result = NONE;
	if (child_index != NONE)
	{
		s_object *child = OBJECT_HEADER(child_index)->object;
		long i = 0;
		do
		{
			if (child->attachments.objects[i] == object_index)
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

s_object *object_try_get(long object_index, dword type_mask);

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
		s_object *parent = object_try_get(parent_index, 3);
		if (parent)
		{
			s_object_tag *tag = OBJECT_TAG(parent);
			if (!(TEST_FIELD_BIT(tag->inherits_weapon_control) && parent->parent_index != NONE
				&& ((1 << OBJECT_HEADER(parent->parent_index)->type) & 3)))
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

// Tests whether the barrel can fire again. Heat can lengthen the interval between shots.
// out_a allows the burst to end when the trigger is released. out_b forces it to end at the maximum
// shot count or after a dry fire (bit 6), even if the trigger is still held.
// @retail 0x102100
bool weapon_barrel_shot_is_due(short link_index, long object_index, bool *out_a, bool *out_b)
{
	s_object *object = OBJECT_HEADER(object_index)->object;
	s_object_link *link = &object->links[link_index];
	s_tag_link *tag_link = &OBJECT_TAG(object)->links[link_index];
	bool result = false;
	bool blocked = false;
	real rate;

	real duration = (tag_link->end - tag_link->start) * link->rate + tag_link->start;
	if (duration > 0.0001f)
		rate = (real)g_game_time_globals->ticks_per_second / duration;
	else
		rate = 0.0f;

	if (OBJECT_TAG(object)->heat_delay_scale > 0.0f)
		rate = (object->heat * OBJECT_TAG(object)->heat_delay_scale + 1.0f) * rate;

	/* The other barrel can block this shot during its burst, its recovery or both. */
	bool flag9 = TEST_FIELD_BIT(tag_link->waits_for_burst_end);
	if ((flag9 || TEST_FIELD_BIT(tag_link->waits_for_recovery_end)) && OBJECT_TAG(object)->link_count > 1)
	{
		s_object_link *other = &object->links[link_index == 0];

		if (other->state == 1 && flag9)
			blocked = true;
		if ((other->state == 3 || other->state == 2) && TEST_FIELD_BIT(tag_link->waits_for_recovery_end))
			blocked = true;
	}

	if (!blocked)
	{
		if (!link->time || (real)link->timer + 1.0f >= rate)
			result = true;
	}

	if (tag_link->minimum && link->time < tag_link->minimum)
	{
		*out_a = false;
		*out_b = false;
	}
	else if (tag_link->maximum && link->time >= tag_link->maximum)
	{
		*out_a = false;
		*out_b = true;
		result = false;
	}
	else
	{
		*out_a = true;
		*out_b = false;
	}

	if (link->flags & 0x40)
	{
		result = false;
		*out_b = true;
	}
	else if (result)
	{
		s_object *holder = OBJECT_HEADER(object_index)->object;
		if ((holder->item_flags & 1) && holder->child_index != NONE)
		{
			s_object *child = weapon_holder_get_object(holder->child_index);
			short first = child->attachments.first;
			long first_index = NONE;
			if (first != NONE)
				first_index = child->attachments.objects[first];

			child = weapon_holder_get_object(holder->child_index);
			short second = child->attachments.second;
			long second_index = NONE;
			if (second != NONE)
				second_index = child->attachments.objects[second];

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
				if (other->tag_index == object->tag_index && other->links[link_index].state == 1 && !other->links[link_index].timer)
					result = false;
			}
		}

		if (result && 1.0f > rate && rate > 0.0001f)
			link->accumulator += 1.0f / rate;
	}
	return result;
}

// Gets how far a trigger is charged, from 0 to 1.
// @retail 0x102070
real weapon_trigger_get_charge_fraction(long object_index, short slot_index)
{
	s_object *object = OBJECT_HEADER(object_index)->object;
	s_object_tag *tag = OBJECT_TAG(object);
	real result = 0.0f;

	if (tag->slot_count > slot_index)
	{
		s_object_slot *slot = &object->slots[slot_index];
		switch (slot->state)
		{
		case 1:
			result = 1.0f - (real)slot->value / tag->slots[slot_index].duration * g_game_time_globals->rate;
			break;
		case 2:
			result = 1.0f;
			break;
		}
	}
	return result;
}
