// @flags /O2 /Ob1 /Gr
/* UNIT_REQUEST_BY_TYPE.CPP: a unit request with no arguments (an outside function
   lane I's handlers call) */

#include "base_definitions.h"
#include "slot_handler.h"
#include <string.h>

// Sends a unit request with the specified type and all arguments cleared.
// @retail 0xe68c0
bool unit_request_by_type(long unit_index, long type)
{
	s_unit_request request;

	memset(&request, 0, sizeof(request));

	request.type = type;
	return unit_request_dispatch(unit_index, &request);
}
