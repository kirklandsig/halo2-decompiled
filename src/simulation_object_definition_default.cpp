// @flags /O2 /Gr
/* By default, the simulation accepts an entity once v25 finds an object index.
   Object types can override v32 to require an additional check. */

#include "base_definitions.h"
#include "globals.h"
#include "game_engine_interface.h"
#include "simulation_objects.h"

// @retail 0xa45d0
bool c_object_type_definition::v32(long object_index)
{
	return true;
}
