// @flags /O2 /GL-
// Physics shutdown releases the registered services and streams while the allocator is still available.
#include "havok_memory_pools.h"
#include "havok_sized_reference.h"
#include "havok_library_shutdown.h"
#include "havok_service_replacement.h"

class c_havok_error_handler_interface;
class c_havok_output_stream_source;
void __cdecl havok_registered_services_release();
unsigned char g_havok_library_started;

// @retail 0x2d7f00
int __cdecl havok_library_shut_down()
{
	if (g_havok_library_started == 1)
	{
		havok_registered_services_release();
		havok_set_error_handler(0);
		havok_set_output_streams(0);
		havok_set_stream_factory(0);
		havok_set_memory_allocator(0);
		g_havok_library_started = 0;
	}
	return 0;
}
