// @flags /O2 /GL- /GX
// Havok (third-party physics library): creates the service that keeps a list of 8-byte elements
// (havok_array_service.h).
#include "havok_array_service.h"

// Returns a new service with an empty list. The caller holds its only reference.
// @retail 0x2dc150
c_havok_array_service *__cdecl havok_array_service_make()
{
	return new c_havok_array_service();
}
