// @flags /O2 /Gr
#include "object_kinds.h"
#include "layout_checks.h"
#include "object_datum.h"
#include "globals.h"
#include "path_machine_removal.h"
#include "vocalization_selection.h"

enum
{
	k_path_node_binding_count = 100
};

// The first field of s_output_entry in vocalization_selection.cpp identifies the owner.
struct s_path_node_binding_view
{
	long object_index;
	byte unknown04[0xc];
};
CHECK_SIZE(s_path_node_binding_view, 0x10);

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
			if (((s_path_node_binding_view *)g_path_node_bindings)[binding_index].object_index == object_index)
				((s_path_node_binding_view *)g_path_node_bindings)[binding_index].object_index = NONE;
		}
	}
}
