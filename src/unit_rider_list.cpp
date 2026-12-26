// @flags /O2 /Gr
/* Lists the units that ride an object, for the script function behind hs_evaluate_vehicle_riders. */

#include "object_kinds.h"
#include "unit_record.h"
#include "globals.h"
#include "unit_rider_list.h"
#include "object_list_creation.h"

// Makes a new object list of the units seated directly on the object, in reverse child order.
// Returns NONE without an object or when no list is free.
// @retail 0x11b040
long object_list_new_from_riders(long object_index)
{
	long list_index = NONE;

	if (object_index != NONE)
	{
		s_record_pool *objects = g_object_headers;
		s_object_common_datum *object =
			((s_object_header_datum *)objects->data)[object_index & k_object_pool_index_mask].object;

		list_index = object_list_create();
		if (list_index != NONE)
		{
			long child_index = object->first_child_index;
			while (child_index != NONE)
			{
				s_unit_record *child = (s_unit_record *)
					((s_object_header_datum *)objects->data)[child_index & k_object_pool_index_mask].object;
				if ((1 << child->object_type) & k_object_unit_mask && child->parent_seat_index != NONE)
					object_list_prepend(list_index, child_index);
				child_index = child->next_sibling_index;
			}
		}
	}
	return list_index;
}
