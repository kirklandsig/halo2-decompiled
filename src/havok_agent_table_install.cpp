// @flags /O2 /GL-
// Havok (third-party physics library): filling the tables of the collision dispatcher: the contact factories
// by response type, the handlers by pair of shape types, and the masks of the types that are handled as
// others.
#include "havok_dispatcher_views.h"
#include "havok_agent_table.h"

static inline void havok_contact_factory_replace_reference(c_havok_referenced_object *&slot, c_havok_referenced_object *object)
{
	object->reference_count++;
	c_havok_referenced_object *old = slot;
	if (--old->reference_count == 0)
	{
		delete old;
	}
	slot = object;
}

// Puts an object in the whole row and the whole column of a collision response type.
// @retail 0x2e5a20
void c_havok_contact_factory_table::set_all(c_havok_referenced_object *object, long index)
{
	for (int i = 0; i < 8; i++)
	{
		havok_contact_factory_replace_reference(entry[i][index], object);
		havok_contact_factory_replace_reference(entry[index][i], object);
	}
}

#include "havok_agent_table.h"
#include "havok_string_operations.h"

char const *__cdecl havok_shape_type_get_name(long type);

// Installs handlers for a pair of shape types, and before that for every type that is handled as one of the
// two. The type -1 stands for the types 1 to 31. The pair that was registered goes along unchanged as the
// last two types and is what the records keep. The warning about replacing more special handlers is written
// into a buffer but not shown, and the handlers are replaced all the same.
// @retail 0x2e5a90
void s_havok_collision_dispatcher::havok_agent_table_install_pair(s_havok_agent_callbacks const *handlers, long first_type, long second_type,
	long first_type_again, long second_type_again, long level)
{
	has_installed_agents = 1;
	for (long index = 0; index < alternate_types.size; ++index)
	{
		s_havok_alternate_shape_type const &alternate = alternate_types.data[index];
		if (alternate.alternate == first_type || alternate.alternate == second_type)
		{
			if (alternate.alternate == first_type)
				havok_agent_table_install_pair(handlers, alternate.type, second_type, first_type_again, second_type_again, level + 1);
			else
				havok_agent_table_install_pair(handlers, first_type, alternate.type, first_type_again, second_type_again, level + 1);
		}
	}
	long first_begin = first_type;
	long second_begin = second_type;
	long first_end = first_type + 1;
	long second_end = second_type + 1;
	long registration_level = level;
	if (first_type == -1)
	{
		first_begin = 1;
		first_end = 32;
		++registration_level;
	}
	if (second_type == -1)
	{
		second_begin = 1;
		second_end = 32;
		++registration_level;
	}
	for (long first = first_begin; first < first_end; ++first)
	{
		for (long second = second_begin; second < second_end; ++second)
		{
			for (long slot = 0; slot < 4; ++slot)
				handler_tables[slot][first][second] = handlers->handler[slot];
			s_havok_agent_pair_record &record = pair_records[first][second];
			if (checks_overrides && registration_level > record.level)
			{
				char buffer[1024];
				char const *old_first = havok_shape_type_get_name(record.first_type);
				char const *old_second = havok_shape_type_get_name(record.second_type);
				char const *new_first = havok_shape_type_get_name(first_type);
				char const *new_second = havok_shape_type_get_name(second_type);
				havok_string_format_with_limit(buffer, 1000,
					"Agent handling types <%s-%s> would override more specialized agent <%s-%s>\n"
					"Maybe the order of registering your collision agent is wrong, make sure you register your alternate type agents first",
					new_first, new_second, old_first, old_second);
			}
			record.level = registration_level;
			record.first_type = first_type_again;
			record.second_type = second_type_again;
		}
	}
}

// Adds the mask of one shape type to another and to every type that is handled as that one. depth only counts
// the steps.
// @retail 0x2e5ce0
void c_havok_contact_factory_table::havok_agent_table_merge_masks(long target, long source, long depth)
{
	masks[target] |= masks[source];
	for (long i = 0; i < alternate_types.size; i++)
	{
		s_havok_alternate_shape_type const &edge = alternate_types[i];
		if (edge.alternate == target)
		{
			havok_agent_table_merge_masks(edge.type, edge.alternate, depth + 1);
		}
	}
}
