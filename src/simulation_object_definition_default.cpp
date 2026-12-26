// @flags /O2 /Gr
/* The default v32 accepts an object unchanged when a distributed client becomes host.
   v25 calls it for each object the new host takes over. The unit override clears the control
   and seat information received from the old host. */

#include "simulation_objects.h"

// @retail 0xa45d0
bool c_object_type_definition::v32(long object_index)
{
	return true;
}
