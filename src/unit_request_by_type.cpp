// @flags /O2 /Ob1 /Gr
/* Sends a unit a request that needs no arguments, such as to drop its weapon or to leave its seat. The
   types are those of g_unit_request_definition_table. */

#include "base_definitions.h"
#include "slot_handler.h"
#include <string.h>

// Sends a request of the given type with all arguments zero. Returns whether the unit performs it.
// @retail 0xe68c0
bool unit_request_by_type(long unit_index, long type)
{
	s_unit_request request;

	memset(&request, 0, sizeof(request));

	request.type = type;
	return unit_request_dispatch(unit_index, &request);
}
