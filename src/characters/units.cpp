// @flags /O2 /Gr
// The seats of units and the flags that let a unit take controls. A unit is a biped or a vehicle.
// The seat functions test whether a unit fits a seat, list the seats of a unit and find who sits in one.
// unit_set_active sets the flags.

#include "object_kinds.h"
#include "base_definitions.h"
#include "globals.h"
#include "units.h"
#include "animation_state.h"
#include "items.h"
#include "unit_object_type.h"

/* Bit positions in s_unit_object::flags, the state_flags of s_unit_record. */
#define _unit_active_bit 0
#define _unit_controlled_bit 1

/* The place of one of an object's extra blocks: its size in bytes and its offset from the start of the object. */
struct s_object_block_reference
{
	short size;
	short offset;
};

/* The fields of s_unit_record that this file reads or changes. */
struct s_unit_object
{
	long definition_index;
	dword unknown04 : 26;
	dword is_variant_child : 1;
	dword unknown04b : 5;
	byte unknown08[4];
	long next_sibling;
	long first_child;
	long parent_index;
	byte unknown18[0xaa - 0x18];
	byte type;
	byte unknownab[0x10a - 0xab];
	word unknown10a_0 : 2;
	word body_depleted : 1;
	word unknown10a_3 : 13;
	byte unknown10c[0x128 - 0x10c];
	s_object_block_reference animation_state;
	long actor_index;
	long actor_slot_index;
	dword flags;
	byte unknown138[4];
	long player_index;
	byte unknown140[0x1fc - 0x140];
	short parent_seat_index;
	byte unknown1fe[0x218 - 0x1fe];
	long weapon_object_indices[k_unit_weapon_slot_count];
};
CHECK_OFFSET(s_unit_object, animation_state, 0x128);
CHECK_OFFSET(s_unit_object, weapon_object_indices, 0x218);

#define FLAG(bit) (1 << (bit))

// The seat search reads the object type and an s_unit_object pointer from s_object_header_datum.
struct s_unit_object_header
{
	short identifier;
	byte flags;
	byte type;
	byte unknown04[4];
	s_unit_object *object;
};

// A view of s_unit_definition::unit.seats. The seats member is a typed pointer to match the original's code.
struct s_unit_seats
{
	byte unknown000[0x1c8];
	long seat_count;
	s_unit_seat_definition *seats;
};
CHECK_OFFSET(s_unit_seats, seats, 0x1cc);

#define UNIT_OBJECT_HEADER(index) (&((s_unit_object_header *)g_object_headers->data)[(index) & k_record_pool_index_mask])
#define UNIT_OBJECT(index) (UNIT_OBJECT_HEADER(index)->object)
#define UNIT_DEFINITION(object) ((s_unit_seats *)g_tag_instances[(object)->definition_index & k_tag_index_mask].bytes)

// Tells whether the unit can take the specified seat of the object. A vehicle can take any existing seat.
// Other riders need an animation mode named by the seat label. Finding it also requests its resources.
// @retail 0xc8200
bool unit_is_seat_compatible(long unit_index, long object_index, short seat_index)
{
	s_unit_seats *definition = UNIT_DEFINITION(UNIT_OBJECT(object_index));
	bool result = false;

	if (seat_index >= 0 && seat_index < definition->seat_count)
	{
		s_unit_object *unit = UNIT_OBJECT(unit_index);

		if (unit->type == _object_kind_vehicle)
		{
			result = true;
		}
		else
		{
			long label = definition->seats[seat_index].label;
			byte *animation_state = (byte *)unit + unit->animation_state.offset;

			if (animation_can_request_mode(animation_state, label))
				result = true;
		}
	}

	return result;
}

// Adds the seats of a unit and of its variant children, the units that its model variant attaches to it, to the
// caller's list, up to maximum_count in all. Each unit comes before its variant children.
// A dead unit contributes no seats of its own, but its variant children are still searched.
// @retail 0xc8a40
void __stdcall unit_collect_seats(long object_index, s_object_seat *seats, short *count, short maximum_count)
{
	s_unit_object_header *header = UNIT_OBJECT_HEADER(object_index);
	s_unit_object *object = header->object;

	if (*count < maximum_count)
	{
		if (((1 << header->type) & k_object_unit_mask) && !TEST_FIELD_BIT(object->body_depleted))
		{
			s_unit_seats *definition = UNIT_DEFINITION(object);
			long seat_index;

			for (seat_index = 0; seat_index < definition->seat_count; seat_index++)
			{
				if (*count >= maximum_count)
					return;

				seats[*count].seat_index = (short)seat_index;
				seats[*count].object_index = object_index;
				seats[*count].definition = &definition->seats[seat_index];
				(*count)++;
			}
		}

		if (*count < maximum_count)
		{
			long child_index;

			for (child_index = object->first_child; child_index != NONE; )
			{
				s_unit_object *child = UNIT_OBJECT(child_index);

				if (((1 << child->type) & k_object_unit_mask) && TEST_FIELD_BIT(child->is_variant_child))
					unit_collect_seats(child_index, seats, count, maximum_count);

				child_index = child->next_sibling;
			}
		}
	}
}

// Finds the unit that sits in a seat of another unit, or returns NONE if the seat is empty.
// A seat index of NONE can find an unseated child.
// @retail 0xc8f60
long unit_seat_find_seated_child(long unit_index, short seat_index)
{
	long child_index = UNIT_OBJECT(unit_index)->first_child;

	while (child_index != NONE)
	{
		s_unit_object *child = UNIT_OBJECT(child_index);

		if (((1 << child->type) & k_object_unit_mask) && child->parent_seat_index == seat_index)
			break;

		child_index = child->next_sibling;
	}

	return child_index;
}

// Tells whether the unit is active (see unit_set_active).
// @retail 0xcbf40
bool unit_is_active(long unit_index)
{
	return (UNIT_OBJECT(unit_index)->flags & FLAG(_unit_active_bit)) ? true : false;
}

/* Sets or clears one flag, given by its bit number. */
inline void unit_flags_set(dword *flags, long bit, bool enabled)
{
	if (enabled)
		*flags |= FLAG(bit);
	else
		*flags &= ~FLAG(bit);
}

/* Sets the unit's active and controlled flags to the requested value.
   A player's input reaches only an active unit. Without the controlled flag, a unit's own controls
   are reset on each update unless it wanders.
   An actor, an actor slot (one of the simulation's 16 control slots for actors) or a player forces
   both flags on. Death overrides all three and forces
   both flags off. The function then updates which weapons count as held by a player and chooses
   the unit's driver and gunner again. */
// @retail 0xcbf60 standard
void __stdcall unit_set_active(long unit_index, bool active)
{
	s_unit_object *unit = UNIT_OBJECT(unit_index);
	long slot_index;

	if (unit->actor_index != NONE || unit->actor_slot_index != NONE || unit->player_index != NONE)
		active = true;
	if (TEST_FIELD_BIT(unit->body_depleted))
		active = false;

	unit_flags_set(&unit->flags, _unit_controlled_bit, active);
	unit_flags_set(&unit->flags, _unit_active_bit, active);

	for (slot_index = 0; slot_index < k_unit_weapon_slot_count; slot_index++)
	{
		if (unit->weapon_object_indices[slot_index] != NONE)
			item_update_held_by_player(unit->weapon_object_indices[slot_index]);
	}

	vehicle_update_driver_and_gunner(unit_index);
}
