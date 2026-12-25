// @flags /O2 /Gr
/* Finds the actor that controls an object. */

#include "object_kinds.h"
#include "base_definitions.h"
#include "globals.h"
#include "actor_object_lookup.h"

/* A unit stores its actor index directly. A creature (type 12) stores it in the block at
   creature_offset. */
struct s_actor_object
{
	byte unknown000[0xaa];
	char type;
	byte unknown0ab[0x12c - 0xab];
	long actor_index;
	byte unknown130[0x134 - 0x130];
	long controller_type;
	byte unknown138[0x13a - 0x138];
	short creature_offset;
};

struct s_actor_object_header
{
	byte unknown0[8];
	s_actor_object *object;
};

struct s_actor_creature
{
	byte unknown0[4];
	long actor_index;
};

// Reads the actor index directly for bipeds and vehicles. Only creatures with controller type 0
// use the creature block. Returns NONE if no actor is found.
// @retail 0x1e3480
long actor_get_for_object(long object_index)
{
	long result = NONE;
	s_actor_object *object = ((s_actor_object_header *)g_object_headers->data)[object_index & 0xffff].object;

	if ((1 << object->type) & k_object_unit_mask)
	{
		result = object->actor_index;
	}
	else if (object->type == _object_kind_creature)
	{
		s_actor_creature *creature;
		if (!object->controller_type)
		{
			creature = (s_actor_creature *)((byte *)object + object->creature_offset);
		}
		else
		{
			creature = NULL;
		}

		if (creature)
		{
			result = creature->actor_index;
		}
	}
	return result;
}
