/* Registers the Havok services that havok_registered_services_create creates at startup.
   In the original, a small function for each record links it into the list before the game starts.
   The PC version declares the records and their links here in the same order.
   Each link puts its record at the head, so the last record declared is the first one visited.
   Include this header only once in the program. */

#ifndef HAVOK_SERVICE_RECORDS_H
#define HAVOK_SERVICE_RECORDS_H

#if GAME_BUILD

struct s_havok_registration_link
{
	s_havok_registration_link(s_havok_registration *entry)
	{
		entry->next = g_havok_service_registrations;
		g_havok_service_registrations = entry;
	}
};

typedef c_sized_reference_base *(__cdecl *havok_create_proc)();

/* Writes the record of a service, with what makes it and the global that holds it, and links it into the list. */
#define HAVOK_REGISTER_SERVICE(record, create, holder) \
	s_havok_registration record = { (havok_create_proc)create, 0, (c_sized_reference_base **)&holder }; \
	static s_havok_registration_link record##_link(&record)

class c_reference_name_registry;
class c_havok_startup_hook;
class c_havok_startup_service;
class c_havok_timing_buffer_owner;
class c_havok_processor_clock;
class c_havok_array_service;
class c_havok_pointer_array_service;
class c_havok_text_record_service;
struct s_havok_solver_workspace;

c_reference_name_registry *__cdecl havok_object_name_registry_create();
c_havok_startup_hook *__cdecl havok_startup_hook_create();
c_havok_timing_buffer_owner *__cdecl havok_timing_buffer_owner_create();
c_havok_processor_clock *__cdecl havok_processor_clock_create();
c_havok_array_service *__cdecl havok_array_service_make();
c_sized_reference_base *__cdecl havok_solver_workspace_create();
c_havok_pointer_array_service *__cdecl havok_pointer_array_service_create();
c_havok_text_record_service *__cdecl havok_text_record_service_create();

extern c_reference_name_registry *g_havok_object_name_registry;
extern c_havok_startup_service *g_havok_startup_service;
/* The island solver shares this workspace across islands. */
extern s_havok_solver_workspace *g_484b38;

/* Nothing else reads these five: they hold their services from the start to the end. */
c_havok_timing_buffer_owner *g_havok_timing_buffer_owner;
c_havok_processor_clock *g_havok_processor_clock;
c_havok_array_service *g_havok_array_service;
c_havok_pointer_array_service *g_havok_pointer_array_service;
c_havok_text_record_service *g_havok_text_record_service;

HAVOK_REGISTER_SERVICE(g_havok_object_name_registry_registration, havok_object_name_registry_create,
	g_havok_object_name_registry);
HAVOK_REGISTER_SERVICE(g_havok_startup_hook_registration, havok_startup_hook_create,
	g_havok_startup_service);
HAVOK_REGISTER_SERVICE(g_havok_timing_buffer_registration, havok_timing_buffer_owner_create,
	g_havok_timing_buffer_owner);
HAVOK_REGISTER_SERVICE(g_havok_processor_clock_registration, havok_processor_clock_create,
	g_havok_processor_clock);
HAVOK_REGISTER_SERVICE(g_havok_array_service_registration, havok_array_service_make,
	g_havok_array_service);

/* The same written out for the workspace of the solver, whose function already returns the type that all services have
   in common. The service goes into g_484b38. */
s_havok_registration g_havok_solver_workspace_registration =
	{ havok_solver_workspace_create, 0, (c_sized_reference_base **)&g_484b38 };
static s_havok_registration_link g_havok_solver_workspace_registration_link(&g_havok_solver_workspace_registration);

HAVOK_REGISTER_SERVICE(g_havok_pointer_array_registration, havok_pointer_array_service_create,
	g_havok_pointer_array_service);
HAVOK_REGISTER_SERVICE(g_havok_text_record_registration, havok_text_record_service_create,
	g_havok_text_record_service);

#endif

#endif
