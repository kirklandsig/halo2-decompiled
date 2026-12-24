// @flags /O2 /GL-
// Havok (third-party physics library): a deleting destructor.
#include "havok_reference_base.h"

#include "havok_stream_services.h"

// Creates the service that is called once the other services are in place.
// @retail 0x2da270 deleting c_havok_startup_hook


// Creates the service that is called once the other services are in place.
// @retail 0x2d7f40
c_havok_startup_hook *__cdecl havok_startup_hook_create()
{
	return new c_havok_startup_hook;
}
