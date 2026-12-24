// @flags /O2 /Gr
/* Lists the units that ride an object, for the script function behind hs_evaluate_vehicle_riders. */

#include "base_definitions.h"
#include "globals.h"

/* the object fields that this file reads; an object's children are a chain from first_object_index */
struct s_rider_object_view
{
	byte unknown00[0xc];
	long next_object_index;
	long first_object_index;
	byte unknown14[0xaa - 0x14];
	byte object_type;
	byte unknownab[0x1fc - 0xab];
	short parent_seat_index;
};

struct s_rider_object_header
{
	byte unknown00[8];
	s_rider_object_view *object;
};

long object_list_create(void);
void object_list_prepend(long list_index, long object_index);

// Makes a new object list of the units (object types 0 and 1) that sit in the seats of an object. Units that
// ride on those are not listed. Returns NONE without an object or when no list is free.
// @retail 0x11b040
long object_list_new_from_riders(long object_index)
{
	long list_index = NONE;

	if (object_index != NONE)
	{
		s_record_pool *objects = g_object_headers;
		s_rider_object_view *object = ((s_rider_object_header *)objects->data)[object_index & 0xffff].object;

		list_index = object_list_create();
		if (list_index != NONE)
		{
			long child_index = object->first_object_index;
			while (child_index != NONE)
			{
				s_rider_object_view *child = ((s_rider_object_header *)objects->data)[child_index & 0xffff].object;
				if ((1 << child->object_type) & 3 && child->parent_seat_index != NONE)
					object_list_prepend(list_index, child_index);
				child_index = child->next_object_index;
			}
		}
	}
	return list_index;
}
