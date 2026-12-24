// @flags /O2 /Gr
/* One method of c_object_type_definition, in a file of its own to match the original's code. */

#include "base_definitions.h"
#include "globals.h"
#include "engine_peer.h"
#include "simulation_objects.h"

// An entity with an object is valid, unless the entity type has a test of its own.
// @retail 0xa45d0
bool c_object_type_definition::v32(long a)
{
	return true;
}
