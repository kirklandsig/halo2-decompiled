// @flags /O2 /GL-
// Each setter releases the old service, then takes over the caller's reference to the replacement.
// Passing null clears the service.
// The allocator uses a 32-bit reference count. The error handler, output stream pair and stream factory
// use the 16-bit count in the header that also stores the allocation size.
#include "havok_memory_pools.h"
#include "havok_sized_reference.h"
#include "havok_service_replacement.h"
#include "havok_error_report.h"
#include "havok_output_streams.h"
#include "havok_reference.h"

class c_havok_error_handler_interface;
c_havok_output_stream_source *g_havok_output_streams;
c_sized_reference_base *g_havok_stream_factory;

// Drop one reference and delete the service when its count reaches zero.
// If the service lies in the tag data of the loaded map, restore its last reference instead.
static void release_service(c_sized_reference_base *service)
{
	--service->reference_count;
	if (service->reference_count == 0)
	{
		if (havok_object_is_cache_resident((long)service))
			service->reference_count = 1;
		else
			delete service;
	}
}

// @retail 0x2d6fe0
void __cdecl havok_set_memory_allocator(c_havok_abstract_allocator *replacement)
{
	if (g_havok_memory_allocator)
		((c_havok_abstract_allocator *)g_havok_memory_allocator)->drop_reference();
	g_havok_memory_allocator = (c_havok_block_release_view *)replacement;
}

// @retail 0x2d73f0
void __cdecl havok_set_error_handler(c_havok_error_handler_interface *replacement)
{
	if (g_havok_error_handler)
		release_service((c_sized_reference_base *)g_havok_error_handler);
	g_havok_error_handler = replacement;
}

// @retail 0x2d7460
void __cdecl havok_set_output_streams(c_havok_output_stream_source *replacement)
{
	if (g_havok_output_streams)
		release_service((c_sized_reference_base *)g_havok_output_streams);
	g_havok_output_streams = replacement;
}

// @retail 0x2d74d0
void __cdecl havok_set_stream_factory(c_sized_reference_base *replacement)
{
	if (g_havok_stream_factory)
		release_service(g_havok_stream_factory);
	g_havok_stream_factory = replacement;
}
