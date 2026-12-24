// @flags /O2 /GL- /GX
// /GX as for 0x2dc190 and 0x2dc1c0: retail lays out this factory (49 bytes),
// the deleting destructor 0x2dc190 (40) and the destructor 0x2dc1c0 (92) back
// to back, as one object, and 0x2dc190 calls 0x2dc1c0 instead of inlining it,
// the shape /GX gives here. The factory's code is the same either way.
// Havok (third-party physics library): creates an object holding an empty
// array that does not own its storage.
#include "havok_array_service.h"

// Creates the service that holds a list of eight-byte elements, empty at first.
// @retail 0x2dc150
c_havok_array_service *__cdecl havok_array_service_make()
{
	return new c_havok_array_service();
}
