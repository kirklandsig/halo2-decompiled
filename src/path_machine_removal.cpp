// @flags /O2 /Gr
// Takes a deleted machine out of the table that binds pathfinding data to object nodes.
#include "object_kinds.h"
#include "layout_checks.h"
#include "object_datum.h"
#include "globals.h"
#include "path_machine_removal.h"
#include "path_node_bindings.h"

CHECK_SIZE(s_path_node_binding, 0x10);

// Clear every binding of the deleted machine. A machine can have several nodes in the table.
// Path points that still refer to those entries will fall back to their stored coordinates.
// @retail 0x2103d0
void path_on_machine_deleted(long object_index)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	if (object->object_type == _object_kind_machine)
	{
		for (long binding_index = 0; binding_index < k_path_node_binding_count; binding_index++)
		{
			if (g_path_node_bindings[binding_index].object_index == object_index)
				g_path_node_bindings[binding_index].object_index = NONE;
		}
	}
}
