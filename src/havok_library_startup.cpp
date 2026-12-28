// @flags /O2 /GL- /GX
// Physics startup supplies the allocator, streams and error handler that registered services use.
// havok_library_start_up at the end does it all.
#include "havok_stream_services.h"
#include "havok_default_error_handler.h"
#include "havok_buffered_reader.h"
#include "havok_stdio_writer.h"
#include "havok_memory_pools.h"
#include "havok_library_startup.h"
#include "havok_library_shutdown.h"
#include "game_havok_memory.h"
#include "havok_service_replacement.h"

// Makes the array empty, with no storage.
static __forceinline void initialize_empty_array(s_havok_growable_array *array)
{
	array->data = 0;
	array->size = 0;
	// The high bit tells the destructor there is no owned storage to release.
	array->capacity_and_flags = k_havok_array_unowned_flag;
}

// Initializes the default error handler with empty lists of silenced locations and report IDs.
inline c_havok_default_error_handler::c_havok_default_error_handler()
{
	initialize_empty_array((s_havok_growable_array *)&silenced_locations);
	initialize_empty_array((s_havok_growable_array *)&silenced_ids);
}

class c_havok_startup_service
{
public:
	virtual void destructor_slot() = 0;
	virtual void initialize() = 0;
};

// Service registration supplies this object. The default one's initialize does nothing.
c_havok_startup_service *g_havok_startup_service;
void __cdecl havok_registered_services_create();

// Release the error handler's list of silenced report IDs, then its list of silenced locations.
// The compiler supplies the destructor. The deleting destructor can also return the handler's
// own storage to the physics allocator.
// @retail 0x2d84e0 deleting c_havok_default_error_handler
// @retail 0x2d8510 destructor c_havok_default_error_handler

// Installs the allocator, the streams and the error handler, creates the registered services and then runs
// the startup service among them. Returns zero even on repeated calls, which leave the services in place.
// @retail 0x2d8780
int __cdecl havok_library_start_up()
{
	if (s_havok_boolean_flag(g_havok_library_started == 0).value)
	{
		havok_set_memory_allocator(havok_get_game_allocator());
		// The service setters receive the interfaces at the start of the new objects.
		havok_set_stream_factory((c_sized_reference_base *)new c_havok_file_stream_factory);
		havok_set_output_streams((c_havok_output_stream_source *)new c_havok_standard_streams);
		havok_set_error_handler((c_havok_error_handler_interface *)new c_havok_default_error_handler);
		havok_registered_services_create();
		g_havok_startup_service->initialize();
		g_havok_library_started = 1;
	}
	return 0;
}
