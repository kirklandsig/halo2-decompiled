// @flags /O2 /GL-
// Havok service replacement: release the previous singleton before installing
// its replacement. The allocator uses a long reference count; the other
// services use the sized-reference header and the game's release callback.
#include "havok_memory_pools.h"
#include "sized_reference_a9ef0.h"

class c_havok_error_handler_interface;
class c_havok_output_stream_source;
extern c_havok_error_handler_interface *g_havok_error_handler;
extern c_havok_output_stream_source *g_havok_output_streams;
c_sized_reference_base *g_havok_stream_factory;
bool __cdecl havok_object_is_cache_resident(long value);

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

// Releases the shared allocator and puts another in its place.
// @retail 0x2d6fe0
void __cdecl havok_set_memory_allocator(c_havok_abstract_allocator *replacement)
{
	if (g_havok_memory_allocator)
		((c_havok_abstract_allocator *)g_havok_memory_allocator)->drop_reference();
	g_havok_memory_allocator = (c_allocator *)replacement;
}

// Releases the shared error handler and puts another in its place.
// @retail 0x2d73f0
void __cdecl havok_set_error_handler(c_havok_error_handler_interface *replacement)
{
	if (g_havok_error_handler)
		release_service((c_sized_reference_base *)g_havok_error_handler);
	g_havok_error_handler = replacement;
}

// Releases the shared pair of output streams and puts another in its place.
// @retail 0x2d7460
void __cdecl havok_set_output_streams(c_havok_output_stream_source *replacement)
{
	if (g_havok_output_streams)
		release_service((c_sized_reference_base *)g_havok_output_streams);
	g_havok_output_streams = replacement;
}

// Releases the shared stream factory and puts another in its place.
// @retail 0x2d74d0
void __cdecl havok_set_stream_factory(c_sized_reference_base *replacement)
{
	if (g_havok_stream_factory)
		release_service(g_havok_stream_factory);
	g_havok_stream_factory = replacement;
}
