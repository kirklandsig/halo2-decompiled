// @flags /O2 /Gr
/* When a distributed client becomes host, v25 calls v32 for each object it takes over. The default accepts
   the object unchanged. The unit override clears the control and seat information received from the old host. */

#include "simulation_objects.h"

// @retail 0xa45d0
bool c_object_type_definition::v32(long object_index)
{
	return true;
}
