// @flags /O2 /GL- /GX
// Creates the service that keeps a list of 8-byte elements (physlib_array_service.h).
#include "physlib_array_service.h"

// Returns a new service with an empty list. The caller holds its only reference.
// @retail 0x2dc150
c_physlib_array_service *__cdecl physlib_array_service_make()
{
	return new c_physlib_array_service();
}
