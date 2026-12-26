// @flags /O2 /Ob1 /Gr
#include "unit_requests.h"
#include <string.h>

// Sends a unit a request by type alone, as when a player drops a weapon or an actor leaves a seat.
// All arguments are zero, so a vehicle exit requests an unhurried dismount.
// @retail 0xe68c0
bool unit_request_by_type(long unit_index, long type)
{
	s_unit_request request;

	memset(&request, 0, sizeof(request));

	request.type = type;
	return unit_request_dispatch(unit_index, &request);
}
