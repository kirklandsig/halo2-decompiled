// @flags /O2 /GL-
// Havok calls the startup hook after installing its services. This implementation does nothing.
#include "havok_reference_base.h"

#include "havok_stream_services.h"

// @retail 0x2da270 deleting c_havok_startup_hook

// @retail 0x2d7f40
c_havok_startup_hook *__cdecl havok_startup_hook_create()
{
	return new c_havok_startup_hook;
}
