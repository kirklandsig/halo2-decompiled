// @flags /O2 /Gr
/* UNITS.CPP: the seats of units */

#include "base_definitions.h"
#include "globals.h"
#include "units.h"

/* where a block of an object's data lives, relative to the object */
struct s_object_header_block_reference
{
	short size;
	short offset;
};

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
	word is_body_depleted : 1;
	word unknown10a_3 : 13;
	byte unknown10c[0x128 - 0x10c];
	s_object_header_block_reference animation_state;
	long actor_index;
	long actor_slot_index;
	dword flags;
	byte unknown138[4];
	long player_index;
	byte unknown140[0x1fc - 0x140];
	short parent_seat_index;
	byte unknown1fe[0x218 - 0x1fe];
	long weapon_object_indices[4];
};

#define FLAG(bit) (1 << (bit))
#define TEST_FLAG(flags, bit) (((flags) & FLAG(bit)) != 0)
#define SET_FLAG(flags, bit, value) ((value) ? ((flags) |= FLAG(bit)) : ((flags) &= ~FLAG(bit)))

struct s_unit_object_header
{
	short identifier;
	byte flags;
	byte type;
	byte unknown04[4];
	s_unit_object *object;
};

struct s_unit_definition
{
	byte unknown000[0x1c8];
	long seat_count;
	s_unit_seat_definition *seats;
};

#define UNIT_OBJECT_HEADER(index) (&((s_unit_object_header *)g_object_headers->data)[(index) & 0xffff])
#define UNIT_OBJECT(index) (UNIT_OBJECT_HEADER(index)->object)
#define UNIT_DEFINITION(object) ((s_unit_definition *)g_tag_instances[(object)->definition_index & 0xffff].bytes)

bool animation_can_request_mode(void *data, long label);

// Checks the seat index and requires its animation mode unless the rider is a vehicle.
// @retail 0xc8200
bool unit_is_seat_compatible(long unit_index, long object_index, short seat_index)
{
	s_unit_definition *definition = UNIT_DEFINITION(UNIT_OBJECT(object_index));
	bool result = false;

	if (seat_index >= 0 && seat_index < definition->seat_count)
	{
		s_unit_object *unit = UNIT_OBJECT(unit_index);

		if (unit->type == 1)
		{
			result = true;
		}
		else
		{
			long label = definition->seats[seat_index].label;
			byte *data = (byte *)unit + unit->animation_state.offset;

			if (animation_can_request_mode(data, label))
				result = true;
		}
	}

	return result;
}

// Lists seats on the object and its attached units up to the supplied limit.
// @retail 0xc8a40
void __stdcall unit_collect_seats(long object_index, s_object_seat *seats, short *count, short maximum_count)
{
	s_unit_object_header *header = UNIT_OBJECT_HEADER(object_index);
	s_unit_object *object = header->object;

	if (*count < maximum_count)
	{
		if (((1 << header->type) & 3) && !TEST_FIELD_BIT(object->is_body_depleted))
		{
			s_unit_definition *definition = UNIT_DEFINITION(object);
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

				if (((1 << child->type) & 3) && TEST_FIELD_BIT(child->is_variant_child))
					unit_collect_seats(child_index, seats, count, maximum_count);

				child_index = child->next_sibling;
			}
		}
	}
}

// Finds the child unit in the specified seat or returns -1 if it is empty.
// @retail 0xc8f60
long unit_seat_find_seated_child(long unit_index, short seat_index)
{
	long child_index = UNIT_OBJECT(unit_index)->first_child;

	while (child_index != NONE)
	{
		s_unit_object *child = UNIT_OBJECT(child_index);

		if (((1 << child->type) & 3) && child->parent_seat_index == seat_index)
			break;

		child_index = child->next_sibling;
	}

	return child_index;
}

void item_update_held_by_player(long item_index);
void __stdcall vehicle_update_driver_and_gunner(long vehicle_index);

/* whether the unit's object flag 0 is set */
// @retail 0xcbf40
bool unit_is_active(long unit_index)
{
	return (UNIT_OBJECT(unit_index)->flags & FLAG(0)) ? true : false;
}

inline void unit_flags_set(dword *flags, long bit, bool value)
{
	if (value)
		*flags |= FLAG(bit);
	else
		*flags &= ~FLAG(bit);
}

/* the standard marker (docs/DECOMPILING.md): (1) with it this body matches
   byte for byte; without it LTCG passes the unit in ebx and the bool in a
   register. (2) retail holds no reference to 0xcbf60's address, and all its
   callers (simulation_unit_begin_actor, simulation_unit_release_actor_slot, simulation_unit_assign_actor_slot,
   player_set_unit twice, actor_take_control, actor_unlink_from_unit, actor_release_and_unlink,
   actor_neutralize_unit_controls, actor_apply_unit_controls, recorded_animation_start,
   recorded_animation_update) are LTCG code that pushes both arguments. (3) tried: modifying the parameter, the
   SET_FLAG macro, a conditional-assignment helper and a returning helper; all keep the register convention. */
/* sets the unit's object flags 0 and 1: always while anything at 0x12c,
   0x130 or 0x13c is set, never while flag10a_2 is set; then updates the
   unit's weapons and the unit (vehicle_update_driver_and_gunner) */
// @retail 0xcbf60 standard
void __stdcall unit_set_active(long unit_index, bool active)
{
	s_unit_object *unit = UNIT_OBJECT(unit_index);
	long weapon_index;

	if (unit->actor_index != NONE || unit->actor_slot_index != NONE || unit->player_index != NONE)
		active = true;
	if (TEST_FIELD_BIT(unit->is_body_depleted))
		active = false;

	unit_flags_set(&unit->flags, 1, active);
	unit_flags_set(&unit->flags, 0, active);

	for (weapon_index = 0; weapon_index < 4; weapon_index++)
	{
		if (unit->weapon_object_indices[weapon_index] != NONE)
			item_update_held_by_player(unit->weapon_object_indices[weapon_index]);
	}

	vehicle_update_driver_and_gunner(unit_index);
}
