// @flags /O2 /GL-
// Physics shutdown releases the registered services and streams while the allocator is still available.
#include "physlib_memory_pools.h"
#include "physlib_sized_reference.h"
#include "physlib_shutdown.h"
#include "physlib_service_replacement.h"

class c_physlib_error_handler_interface;
class c_physlib_output_stream_source;
void __cdecl physlib_registered_services_release();
unsigned char g_physlib_started;

// @retail 0x2d7f00
int __cdecl physlib_shut_down()
{
	if (g_physlib_started == 1)
	{
		physlib_registered_services_release();
		physlib_set_error_handler(0);
		physlib_set_output_streams(0);
		physlib_set_stream_factory(0);
		physlib_set_memory_allocator(0);
		g_physlib_started = 0;
	}
	return 0;
}
