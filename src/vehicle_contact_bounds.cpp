// @flags /O2 /Gr
/* Reads the box of a vehicle's contact query from the vehicle's physics definition. */

#include "base_definitions.h"
#include "vehicle_contact_bounds.h"

struct s_havok_component;

/* Each local axis has a lower and an upper bound, in x, y, z order. */
struct s_physics_vector_pair
{
	real values[6];
};

/* Bit 0 of flags indicates that the box is present. */
struct s_physics_vector_source
{
	byte unknown00[0x3c];
	dword flags;
	byte unknown40[8];
	s_physics_vector_pair vectors;
};

struct s_physics_vector_block
{
	byte unknown00[0x4c];
	long count;
	s_physics_vector_source *data;
};

/* Copies six bounds into the buffer. Returns false if the block is empty or its first element lacks a box.
   The component is unused. The parameter order matches the original's code. */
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
