/* Registers the services that physlib_registered_services_create creates at startup.
   In the original, a small function for each record links it into the list before the game starts.
   The PC version declares the records and their links here in the same order.
   Each link puts its record at the head, so the last record declared is the first one visited.
   Include this header only once in the program. */

#ifndef PHYSLIB_SERVICE_RECORDS_H
#define PHYSLIB_SERVICE_RECORDS_H

#if GAME_BUILD

struct s_physlib_registration_link
{
	s_physlib_registration_link(s_physlib_registration *entry)
	{
		entry->next = g_physlib_service_registrations;
		g_physlib_service_registrations = entry;
	}
};

typedef c_sized_reference_base *(__cdecl *physlib_create_proc)();

/* Writes the record of a service, with what makes it and the global that holds it, and links it into the list. */
#define PHYSLIB_REGISTER_SERVICE(record, create, holder) \
	s_physlib_registration record = { (physlib_create_proc)create, 0, (c_sized_reference_base **)&holder }; \
	static s_physlib_registration_link record##_link(&record)

class c_reference_name_registry;
class c_physlib_startup_hook;
class c_physlib_startup_service;
class c_physlib_timing_buffer_owner;
class c_physlib_processor_clock;
class c_physlib_array_service;
class c_physlib_pointer_array_service;
class c_physlib_text_record_service;
struct s_physlib_solver_workspace;

c_reference_name_registry *__cdecl physlib_object_name_registry_create();
c_physlib_startup_hook *__cdecl physlib_startup_hook_create();
c_physlib_timing_buffer_owner *__cdecl physlib_timing_buffer_owner_create();
c_physlib_processor_clock *__cdecl physlib_processor_clock_create();
c_physlib_array_service *__cdecl physlib_array_service_make();
c_sized_reference_base *__cdecl physlib_solver_workspace_create();
c_physlib_pointer_array_service *__cdecl physlib_pointer_array_service_create();
c_physlib_text_record_service *__cdecl physlib_text_record_service_create();

extern c_reference_name_registry *g_physlib_object_name_registry;
extern c_physlib_startup_service *g_physlib_startup_service;
/* The island solver shares this workspace across islands. */
extern s_physlib_solver_workspace *g_484b38;

/* Nothing else reads these five: they hold their services from the start to the end. */
c_physlib_timing_buffer_owner *g_physlib_timing_buffer_owner;
c_physlib_processor_clock *g_physlib_processor_clock;
c_physlib_array_service *g_physlib_array_service;
c_physlib_pointer_array_service *g_physlib_pointer_array_service;
c_physlib_text_record_service *g_physlib_text_record_service;

PHYSLIB_REGISTER_SERVICE(g_physlib_object_name_registry_registration, physlib_object_name_registry_create,
	g_physlib_object_name_registry);
PHYSLIB_REGISTER_SERVICE(g_physlib_startup_hook_registration, physlib_startup_hook_create,
	g_physlib_startup_service);
PHYSLIB_REGISTER_SERVICE(g_physlib_timing_buffer_registration, physlib_timing_buffer_owner_create,
	g_physlib_timing_buffer_owner);
PHYSLIB_REGISTER_SERVICE(g_physlib_processor_clock_registration, physlib_processor_clock_create,
	g_physlib_processor_clock);
PHYSLIB_REGISTER_SERVICE(g_physlib_array_service_registration, physlib_array_service_make,
	g_physlib_array_service);

/* The same written out for the workspace of the solver, whose function already returns the type that all services have
   in common. The service goes into g_484b38. */
s_physlib_registration g_physlib_solver_workspace_registration =
	{ physlib_solver_workspace_create, 0, (c_sized_reference_base **)&g_484b38 };
static s_physlib_registration_link g_physlib_solver_workspace_registration_link(&g_physlib_solver_workspace_registration);

PHYSLIB_REGISTER_SERVICE(g_physlib_pointer_array_registration, physlib_pointer_array_service_create,
	g_physlib_pointer_array_service);
PHYSLIB_REGISTER_SERVICE(g_physlib_text_record_registration, physlib_text_record_service_create,
	g_physlib_text_record_service);

#endif

#endif
