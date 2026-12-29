// Check that start-up links the physics library's eight services into one list and makes each one once, in the
// console's order (src/havok_service_registration.cpp).

#include "../../../src/havok_service_registration.cpp"
#include "check.h"

/* Stand-ins for the functions that make the services. Each passes port_make its place in the order in which start-up
   links the records (include/havok_service_records.h), and port_order keeps the order of the calls. */
static int port_made;
static int port_order[16];
static long port_service[16][8];

static void *port_make(int number)
{
	port_order[port_made++] = number;
	return port_service[number];
}
c_reference_name_registry *__cdecl havok_object_name_registry_create() { return (c_reference_name_registry *)port_make(1); }
c_havok_startup_hook *__cdecl havok_startup_hook_create() { return (c_havok_startup_hook *)port_make(2); }
c_havok_timing_buffer_owner *__cdecl havok_timing_buffer_owner_create() { return (c_havok_timing_buffer_owner *)port_make(3); }
c_havok_processor_clock *__cdecl havok_processor_clock_create() { return (c_havok_processor_clock *)port_make(4); }
c_havok_array_service *__cdecl havok_array_service_make() { return (c_havok_array_service *)port_make(5); }
c_sized_reference_base *__cdecl havok_solver_workspace_create() { return (c_sized_reference_base *)port_make(6); }
class c_havok_pointer_array_service;
c_havok_pointer_array_service *__cdecl havok_pointer_array_service_create() { return (c_havok_pointer_array_service *)port_make(7); }
c_havok_text_record_service *__cdecl havok_text_record_service_create() { return (c_havok_text_record_service *)port_make(8); }
c_reference_name_registry *g_havok_object_name_registry;
c_havok_startup_service *g_havok_startup_service;
s_havok_solver_workspace *g_484b38;

/* Count the services in the list, make them and compare the order with the console's. Start-up puts each service in
   front of the ones before it: the console's list goes from the last to the first. */
static void port_test(void)
{
	int count = 0, right = 1;

	for (s_havok_registration *entry = g_havok_service_registrations; entry; entry = entry->next)
		count++;
	printf("%d services in the list\n", count);
	port_check(count == 8, "start-up links the console's eight services");
	havok_registered_services_create();
	printf("made in this order:");
	for (int i = 0; i < port_made; i++)
	{
		printf(" %d", port_order[i]);
		right &= port_order[i] == 8 - i;
	}
	printf("\n");
	port_check(right && port_made == 8, "and each is made once, in the console's order");
}
