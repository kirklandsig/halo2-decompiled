// @flags /O2 /GL-
// Fills the collision dispatcher's tables of contact factories by response type and handlers by pair of shape types.
// Each shape type has a mask of the other types whose handlers it can use, plus its own bit.
#include "physlib_dispatcher_views.h"
#include "physlib_agent_table.h"
#include "physlib_shape_type_names.h"

enum
{
	k_physlib_first_shape_type = 1,
	k_physlib_override_warning_buffer_size = 1024,
	k_physlib_override_warning_limit = 1000
};

static inline void physlib_contact_factory_replace_reference(c_physlib_referenced_object *&slot, c_physlib_referenced_object *object)
{
	object->reference_count++;
	c_physlib_referenced_object *old = slot;
	if (--old->reference_count == 0)
	{
		delete old;
	}
	slot = object;
}

// Sets the contact factory for the whole row and column of a collision response type.
// The new factory and all old factories must be nonnull.
// @retail 0x2e5a20
void c_physlib_contact_factory_table::set_contact_factory_for_response_type(c_physlib_referenced_object *factory, long response_type)
{
	for (int i = 0; i < s_physlib_collision_dispatcher::k_physlib_response_type_count; i++)
	{
		physlib_contact_factory_replace_reference(entry[i][response_type], factory);
		physlib_contact_factory_replace_reference(entry[response_type][i], factory);
	}
}

#include "physlib_string_operations.h"

// Installs handlers for this pair and for each shape type that can use either type's handlers as its
// alternate. Those types come first, one call for each entry of alternate_types that names a type of the pair,
// and each call looks for alternates in turn. Each substitution and each wildcard (-1 for types 1 through 31)
// adds one level. Records retain the originally registered types. With checks enabled, a level above that of
// the handlers already there writes a warning to a local buffer. Replacement still proceeds.
// @retail 0x2e5a90
void s_physlib_collision_dispatcher::physlib_agent_table_install_pair(s_physlib_agent_callbacks const *handlers, long first_type, long second_type,
	long registered_first_type, long registered_second_type, long level)
{
	has_installed_agents = true;
	for (long index = 0; index < alternate_types.size; ++index)
	{
		s_physlib_alternate_shape_type const &alternate = alternate_types.data[index];
		if (alternate.alternate == first_type || alternate.alternate == second_type)
		{
			if (alternate.alternate == first_type)
				physlib_agent_table_install_pair(handlers, alternate.type, second_type,
					registered_first_type, registered_second_type, level + 1);
			else
				physlib_agent_table_install_pair(handlers, first_type, alternate.type,
					registered_first_type, registered_second_type, level + 1);
		}
	}

	// Expand each wildcard into the range of shape types it covers.
	long first_begin = first_type;
	long second_begin = second_type;
	long first_end = first_type + 1;
	long second_end = second_type + 1;
	long registration_level = level;
	if (first_type == _physlib_shape_type_all)
	{
		first_begin = k_physlib_first_shape_type;
		first_end = k_physlib_shape_type_count;
		++registration_level;
	}
	if (second_type == _physlib_shape_type_all)
	{
		second_begin = k_physlib_first_shape_type;
		second_end = k_physlib_shape_type_count;
		++registration_level;
	}

	// Install the four handlers for each concrete pair and record which registration supplied them.
	for (long first = first_begin; first < first_end; ++first)
	{
		for (long second = second_begin; second < second_end; ++second)
		{
			for (long slot = 0; slot < s_physlib_agent_callbacks::k_physlib_agent_handler_count; ++slot)
				handler_tables[slot][first][second] = handlers->handler[slot];
			s_physlib_agent_pair_record &record = pair_records[first][second];
			if (checks_overrides && registration_level > record.level)
			{
				char buffer[k_physlib_override_warning_buffer_size];
				char const *old_first = physlib_shape_type_get_name(record.first_type);
				char const *old_second = physlib_shape_type_get_name(record.second_type);
				char const *new_first = physlib_shape_type_get_name(first_type);
				char const *new_second = physlib_shape_type_get_name(second_type);
				physlib_string_format_with_limit(buffer, k_physlib_override_warning_limit,
					"Agent handling types <%s-%s> would override more specialized agent <%s-%s>\n"
					"Maybe the order of registering your collision agent is wrong, make sure you register your alternate type agents first",
					new_first, new_second, old_first, old_second);
			}
			record.level = registration_level;
			record.first_type = registered_first_type;
			record.second_type = registered_second_type;
		}
	}
}

// Merges the source mask into the target and passes the combined mask to each type that uses the target
// as an alternate. The recursion counts steps in depth but never tests it.
// @retail 0x2e5ce0
void c_physlib_contact_factory_table::physlib_agent_table_merge_masks(long target, long source, long depth)
{
	masks[target] |= masks[source];
	for (long i = 0; i < alternate_types.size; i++)
	{
		s_physlib_alternate_shape_type const &edge = alternate_types[i];
		if (edge.alternate == target)
		{
			physlib_agent_table_merge_masks(edge.type, edge.alternate, depth + 1);
		}
	}
}
