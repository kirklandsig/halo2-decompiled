// @flags /O2 /GL- /GX
// Physics startup supplies the allocator, streams and error handler that registered services use.
// physlib_start_up at the end does it all.
#include "physlib_stream_services.h"
#include "physlib_default_error_handler.h"
#include "physlib_buffered_reader.h"
#include "physlib_stdio_writer.h"
#include "physlib_memory_pools.h"
#include "physlib_startup.h"
#include "physlib_shutdown.h"
#include "game_physlib_memory.h"
#include "physlib_service_replacement.h"

static __forceinline void initialize_empty_array(s_physlib_growable_array *array)
{
	array->data = 0;
	array->size = 0;
	// The high bit tells the destructor there is no owned storage to release.
	array->capacity_and_flags = k_physlib_array_unowned_flag;
}

// Initializes the default error handler with empty lists of silenced locations and report IDs.
inline c_physlib_default_error_handler::c_physlib_default_error_handler()
{
	initialize_empty_array((s_physlib_growable_array *)&silenced_locations);
	initialize_empty_array((s_physlib_growable_array *)&silenced_ids);
}

class c_physlib_startup_service
{
public:
	virtual void destructor_slot() = 0;
	virtual void initialize() = 0;
};

// Service registration supplies this object. The default one's initialize does nothing.
c_physlib_startup_service *g_physlib_startup_service;
void __cdecl physlib_registered_services_create();

// Release the error handler's list of silenced report IDs, then its list of silenced locations.
// The compiler supplies the destructor. The deleting destructor can also return the handler's
// own storage to the physics allocator.
// @retail 0x2d84e0 deleting c_physlib_default_error_handler
// @retail 0x2d8510 destructor c_physlib_default_error_handler

// Installs the allocator, the streams and the error handler, creates the registered services and then runs
// the startup service among them. Returns zero even on repeated calls, which leave the services in place.
// @retail 0x2d8780
int __cdecl physlib_start_up()
{
	if (s_physlib_boolean_flag(g_physlib_started == 0).value)
	{
		physlib_set_memory_allocator(physlib_get_game_allocator());
		// The service setters receive the interfaces at the start of the new objects.
		physlib_set_stream_factory((c_sized_reference_base *)new c_physlib_file_stream_factory);
		physlib_set_output_streams((c_physlib_output_stream_source *)new c_physlib_standard_streams);
		physlib_set_error_handler((c_physlib_error_handler_interface *)new c_physlib_default_error_handler);
		physlib_registered_services_create();
		g_physlib_startup_service->initialize();
		g_physlib_started = 1;
	}
	return 0;
}
