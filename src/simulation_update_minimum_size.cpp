// @flags /O2 /arch:SSE /Gr
/* The size of the smallest part of an update that waits to be sent, for the state of a multiplayer match and
   for the state that all objects share. The network code gets this size together with the relevance of the
   update. Also finds the damage info of an object's model. */

#include "base_definitions.h"
#include "globals.h"
#include "simulation_objects.h"
#include "simulation_update_minimum_size.h"

class c_game_engine_entity_definition;

// Estimates the smallest pending part of s_game_engine_globals_update, including five presence bits.
// The team estimate is fixed at 74 bits even though the team mask controls how many indices are sent.
// No pending shared part gives zero. Game types account for their extra fields separately.
// @retail 0xa4950
long game_engine_globals_minimum_update_bits(c_game_engine_entity_definition const *definition, dword *flags_pointer)
{
	dword flags = *flags_pointer;
	long result = 0x7fffffff;

	if (flags & 0x1)
		result = 0x4a;
	if ((flags & 0x2) && result > 7)
		result = 7;
	if ((flags & 0x4) && result > 6)
		result = 6;
	if ((flags & 0x8) && result > 10)
		result = 10;
	if ((flags & 0x10) && result > 21)
		result = 21;
	if (result == 0x7fffffff)
		result = 0;
	return result;
}

// Gets the size in bits of the smallest part of an object that waits to be sent, or 0 for none. Each size
// includes ten presence bits for body depletion, position, orientation, scale, linear and angular velocity,
// body and shield vitality, model regions and constraints, in that order.
// @retail 0xa6900
void s_object_update_flags::object_minimum_update_bits(long *result_pointer, c_object_type_definition const *definition) const
{
	long result = 0x7fffffff;

	if (flags & 0x2)
		result = 0x3a;
	if ((flags & 0x4) && result > 0x1f)
		result = 0x1f;
	if ((flags & 0x8) && result > 0x11)
		result = 0x11;
	if ((flags & 0x30) && result > 0x21)
		result = 0x21;
	if ((flags & 0x40) && result > 0x13)
		result = 0x13;
	if ((flags & 0x80) && result > 0x13)
		result = 0x13;
	if ((flags & 0x1) && result > 0xb)
		result = 0xb;
	if ((flags & 0x100) && result > 0x3e)
		result = 0x3e;
	if ((flags & 0x200) && result > 0x2f)
		result = 0x2f;
	if (result == 0x7fffffff)
		result = 0;
	*result_pointer = result;
}

/* The lookup returns the first entry of the model's damage information block when the count is positive. */
struct s_model_damage_info_block_view
{
	byte unknown00[0x60];
	long count;
	long first;
};

struct s_object_definition_model_reference
{
	byte unknown00[0x38];
	long model_index;
};

struct s_loaded_tag_address_view
{
	byte unknown00[8];
	byte *data;
	byte unknown0c[4];
};

struct s_object_definition_index_view
{
	long tag_index;
};

struct s_object_pointer_header_view
{
	byte unknown00[8];
	s_object_definition_index_view *object;
};


// Gets the address of the damage info in the model of an object, or 0 when it has none.
// @retail 0xd5b60
long object_get_damage_info(long object_index)
{
	long result = 0;

	if (object_index != NONE)
	{
		s_object_definition_index_view *object = ((s_object_pointer_header_view *)g_object_headers->data)[object_index & 0xffff].object;
		s_object_definition_model_reference *definition = (s_object_definition_model_reference *)g_tag_instances[object->tag_index & 0xffff].bytes;

		if (definition->model_index != NONE)
		{
			s_model_damage_info_block_view *tag = (s_model_damage_info_block_view *)g_tag_instances[definition->model_index & 0xffff].bytes;
			if (tag->count > 0)
				result = tag->first;
		}
	}
	return result;
}
