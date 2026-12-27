// Check that network shutdown changes only the two virtual table pointers in the simulation distribution.
// Value-initialising the objects can clear the surrounding storage too.

#include "../../../src/network_memory_dispose.cpp"
#include <string.h>
#include "check.h"

/* Check the bytes beyond the distribution too, up to the end of the 64 KiB buffer. */
enum
{
	port_spare_bytes = 0x5f3c,
	port_buffer_bytes = sizeof(s_simulation_distribution) + port_spare_bytes
};
static unsigned char port_room[port_buffer_bytes];
char port_network[sizeof(c_lifecycle_network)] __asm__("?g_network_runtime_objects@@3Vc_lifecycle_network@@A");
char port_heap[sizeof(s_network_heap_globals)] __asm__("?g_network_heap@@3Us_network_heap_globals@@A");

void __stdcall network_observer_dispose_connections(void *) {}

static void port_test(void)
{
	int const entity_table = offsetof(s_simulation_distribution_dispatchers, entity_table_vtable);
	int const event_dispatcher = offsetof(s_simulation_distribution_dispatchers, event_dispatcher_vtable);
	int changed = 0;

	memset(port_room, 0xcd, sizeof(port_room));
	g_simulation_distribution = (s_simulation_distribution_dispatchers *)port_room;
	network_memory_dispose();

	for (int i = 0; i < (int)sizeof(port_room); i++)
	{
		changed += port_room[i] != 0xcd && !(i >= entity_table && i < entity_table + sizeof(long)) &&
			!(i >= event_dispatcher && i < event_dispatcher + sizeof(long));
	}
	printf("%d bytes changed beside the two tables\n", changed);
	port_check(*(long *)&port_room[entity_table] != (long)0xcdcdcdcd &&
		*(long *)&port_room[event_dispatcher] != (long)0xcdcdcdcd &&
		!g_simulation_distribution, "both tables are put back and the object is let go");
	port_check(!changed, "and nothing else in it changes");
}
