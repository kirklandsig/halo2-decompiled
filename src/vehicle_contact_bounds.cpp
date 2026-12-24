// @flags /O2 /Gr
/* Reads the box of a vehicle's contact query from the vehicle's physics definition. */

#include "base_definitions.h"

struct s_havok_component;

/* the box: the lower and upper bound on x, then on y, then on z */
struct s_physics_vector_pair
{
	real values[6];
};

/* bit 0 of flags: the definition has the box */
struct s_physics_vector_source
{
	byte unknown00[0x3c];
	dword flags;
	byte unknown40[8];
	s_physics_vector_pair vectors;
};

/* the vehicle's physics definition, as far as it is read here */
struct s_physics_vector_block
{
	byte unknown00[0x4c];
	long count;
	s_physics_vector_source *data;
};

/* Copies the box of the first element to the buffer, which holds six reals; false if the definition has none.
   The component is not used. The order of the parameters matches the original's code. */
// @retail 0x205510
bool vehicle_get_contact_query_bounds(s_havok_component *component, void const *definition_physics, void *buffer)
{
	bool result = false;
	s_physics_vector_block const *block = (s_physics_vector_block const *)definition_physics;
	if (block->count)
	{
		s_physics_vector_source *source = block->data;
		if (source->flags & 1)
		{
			*(s_physics_vector_pair *)buffer = source->vectors;
			result = true;
		}
	}
	return result;
}
