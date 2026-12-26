/* Takes a deleted machine out of the table that binds pathfinding data to the nodes of objects. */
#include "object_kinds.h"
#include "base_definitions.h"
#include "object_datum.h"
#include "globals.h"
#include "path_machine_removal.h"
#include "vocalization_selection.h"

// @flags /O2 /Gr

enum
{
	k_path_node_binding_count = 100
};

struct s_output_clear_view
{
	long object_index;
	byte unknown04[0xc];
};

// Clears every path node binding of the object if it is a machine.
// @retail 0x2103d0
void path_on_machine_deleted(long object_index)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	if (object->object_type == _object_kind_machine)
	{
		for (long i = 0; i < k_path_node_binding_count; i++)
		{
			if (((s_output_clear_view *)g_path_node_bindings)[i].object_index == object_index)
				((s_output_clear_view *)g_path_node_bindings)[i].object_index = NONE;
		}
	}
}
