// @flags /O2 /Ob1 /arch:SSE /Gr
/* Finds an object type by its tag and links the 13 types with their base types at startup.
   Calls their handlers before placement and when loading or unloading a section of the map. The other events are in
   object_dispatch_sse.cpp and object_dispatch.cpp. */

#include "object_kinds.h"
#include "base_definitions.h"
#include "globals.h"
#include "object_lifecycle.h"
#include "object_type_linking.h"
#include "object_placement_data.h"
#include "object_dispatch.h"
#include "object_script_values.h"
#include "tag_links.h"

// Returns the object type whose tag group is that of the given definition, or NONE.
// @retail 0x1088a0
long object_type_find_by_tag(long tag_index)
{
	// The index is read through a pointer to match the original's code.
	long const *tag_index_ptr = &tag_index;
	dword group_tag = g_tag_instances[(short)*tag_index_ptr].group_tag;

	long result = NONE;

	for (long type = 0; type < k_object_type_count; type++)
	{
		if (g_object_type_definition_table[type]->group_tag_bits == group_tag)
		{
			result = type;
			break;
		}
	}
	return result;
}

// Builds the list of object types and runs their setup in list order.
// Appends each table entry, then each type in its hierarchy whose next pointer is still NULL.
// A type at the tail can link to itself when it appears in its own hierarchy.
// The next link or the final NULL overwrites that link.
// @retail 0x1088e0
void object_type_list_link(void)
{
	s_object_type_definition **next = &g_object_type_list;

	for (long type = 0; type < k_object_type_count; type++)
	{
		s_object_type_definition *definition = g_object_type_definition_table[type];

		*next = definition;
		next = &definition->next;
		for (short i = 0; i < NUMBEROF(definition->type_hierarchy); i++)
		{
			s_object_type_definition *hierarchy_entry = definition->type_hierarchy[i];
			if (!hierarchy_entry)
				break;
			if (!hierarchy_entry->next)
			{
				*next = hierarchy_entry;
				next = &hierarchy_entry->next;
			}
		}
	}
	*next = NULL;
	for (s_object_type_definition *definition = g_object_type_list; definition; definition = definition->next)
	{
		if (definition->initialize)
			definition->initialize();
	}
}

// Tells each of the object's types that a new structure (a section of the map) is in use.
// The base types come first and the object's own type last.
// @retail 0x108960
void object_dispatch_structure_loaded(long object_index)
{
	s_object_type_definition *definition = OBJECT_TYPE_DEFINITION_FOR(object_index);
	short i = 0;
	s_object_type_definition **slot = &definition->type_hierarchy[0];
	while (definition->type_hierarchy[i])
	{
		s_object_type_definition *type = *slot;
		if (type->on_structure_loaded)
		{
			type->on_structure_loaded(object_index);
		}
		i++;
		slot = &definition->type_hierarchy[i];
	}
}

// Tells each of the object's types that the current structure (a section of the map) is about to go away.
// The base types come first and the object's own type last.
// @retail 0x1089d0
void object_dispatch_structure_unloading(long object_index)
{
	s_object_type_definition *definition = OBJECT_TYPE_DEFINITION_FOR(object_index);
	short i = 0;
	s_object_type_definition **slot = &definition->type_hierarchy[0];
	while (definition->type_hierarchy[i])
	{
		s_object_type_definition *type = *slot;
		if (type->on_structure_unloading)
		{
			type->on_structure_unloading(object_index);
		}
		i++;
		slot = &definition->type_hierarchy[i];
	}
}

// Lets each type adjust the placement before creation. The caller passes the address of the first
// field of s_object_placement_data. A handler can cancel creation by setting tag_index to NONE.
// @retail 0x108a40
void object_dispatch_adjust_placement(long *placement_tag_index)
{
	s_object_type_definition *definition =
		g_object_type_definition_table[object_type_find_by_tag(((s_object_placement_data *)placement_tag_index)->tag_index)];
	short i = 0;
	s_object_type_definition **slot = &definition->type_hierarchy[0];
	while (definition->type_hierarchy[i])
	{
		s_object_type_definition *type = *slot;
		if (type->adjust_placement)
		{
			type->adjust_placement(placement_tag_index);
		}
		i++;
		slot = &definition->type_hierarchy[i];
	}
}
