// @flags /O2 /GL- /GX
#include "havok_stream_services.h"
#include "havok_default_error_handler.h"
#include "havok_buffered_reader.h"
#include "havok_stdio_writer.h"
#include "havok_memory_pools.h"

static __forceinline void initialize_service_array(s_havok_growable_array *array)
{
	array->data = 0;
	array->size = 0;
	array->capacity_and_flags = 0x80000000;
}
inline c_havok_default_error_handler::c_havok_default_error_handler()
{
	initialize_service_array((s_havok_growable_array *)&counts);
	initialize_service_array((s_havok_growable_array *)&silenced);
}

class c_havok_startup_service
{
public:
	virtual void slot0() = 0;
	virtual void initialize() = 0;
};
// Populated by service registration; its registration records are not modeled here.
c_havok_startup_service *g_havok_startup_service;
extern unsigned char g_havok_library_started;
class c_havok_output_stream_source;
class c_havok_error_handler_interface;
c_havok_abstract_allocator *__fastcall havok_get_game_allocator();
void __cdecl havok_set_memory_allocator(c_havok_abstract_allocator *);
void __cdecl havok_set_stream_factory(c_sized_reference_base *);
void __cdecl havok_set_output_streams(c_havok_output_stream_source *);
void __cdecl havok_set_error_handler(c_havok_error_handler_interface *);
void __cdecl havok_registered_services_create();

// The error handler's destructor is the implicit one: the compiler emits it,
// and the deleting form, in this file, which constructs the handler. It
// releases the silenced ids, then the location counts.
// @retail 0x2d84e0 deleting c_havok_default_error_handler
// @retail 0x2d8510 destructor c_havok_default_error_handler

// Installs the allocator, streams and error handler, then the registered services, unless started.
// @retail 0x2d8780
int __cdecl havok_library_start_up()
{
	if (s_havok_boolean_flag(g_havok_library_started == 0).value)
	{
		havok_set_memory_allocator(havok_get_game_allocator());
		havok_set_stream_factory((c_sized_reference_base *)new c_havok_file_stream_factory);
		havok_set_output_streams((c_havok_output_stream_source *)new c_havok_standard_streams);
		havok_set_error_handler((c_havok_error_handler_interface *)new c_havok_default_error_handler);
		havok_registered_services_create();
		g_havok_startup_service->initialize();
		g_havok_library_started = 1;
	}
	return 0;
}
