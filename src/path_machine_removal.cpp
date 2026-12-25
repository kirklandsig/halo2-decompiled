/* Takes a deleted machine out of the table that binds pathfinding data to the nodes of objects. */
#include "object_kinds.h"
#include "base_definitions.h"
#include "globals.h"
#include "path_machine_removal.h"
#include "vocalization_selection.h"

// @flags /O2 /Gr

struct s_output_object_view
{
	byte unknown00[0xaa];
	byte type;
};

struct s_output_object_header
{
	byte unknown00[8];
	s_output_object_view *object;
};

struct s_output_clear_view
{
	long object_index;
	byte unknown04[0xc];
};

// Clears every path node binding of the object if it is a machine (object type 7).
// @retail 0x2103d0
void path_on_machine_deleted(long object_index)
{
	s_output_object_view *object = ((s_output_object_header *)g_object_headers->data)[object_index & 0xffff].object;
	if (object->type == _object_kind_machine)
	{
		for (long i = 0; i < 100; i++)
		{
			if (((s_output_clear_view *)g_path_node_bindings)[i].object_index == object_index)
				((s_output_clear_view *)g_path_node_bindings)[i].object_index = NONE;
		}
	}
}
