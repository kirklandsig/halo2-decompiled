// @flags /O2 /GL-
// This factory creates the physics library's default startup hook.
// The physics library calls the startup hook after installing its services. This implementation does nothing.
#include "physlib_reference_base.h"

#include "physlib_stream_services.h"

// @retail 0x2da270 deleting c_physlib_startup_hook

// @retail 0x2d7f40
c_physlib_startup_hook *__cdecl physlib_startup_hook_create()
{
	return new c_physlib_startup_hook;
}
