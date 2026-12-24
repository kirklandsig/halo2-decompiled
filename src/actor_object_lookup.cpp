// @flags /O2 /Gr
/* ACTOR_OBJECT_LOOKUP.CPP: the actor of an object (outside function,
   called by the props) */

#include "base_definitions.h"
#include "globals.h"

/* the object as actor_get_for_object reads it: a unit keeps its actor at +0x12c, a
   creature (type 12) in the block at its offset +0x13a */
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

// Returns the actor index of a unit or creature, or -1 if the object has no actor.
// @retail 0x1e3480
long actor_get_for_object(long object_index)
{
	long result = NONE;
	s_actor_object *object = ((s_actor_object_header *)g_object_headers->data)[object_index & 0xffff].object;

	if ((1 << object->type) & 3)
	{
		result = object->actor_index;
	}
	else if (object->type == 12)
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
