// Check that network shutdown changes only the two virtual table pointers in the simulation distribution.
// The distribution tracks event senders and which machines know each entity of the game. Shutdown restores the
// virtual tables of two objects in it, the entity database and the event dispatcher.
// Value-initializing these objects can clear the surrounding storage too.

#include "../../../src/network/network_memory_dispose.cpp"
#include <string.h>
#include "check.h"

/* The distribution lies at the start of a larger buffer, whose other bytes are checked too. */
enum { port_buffer_bytes = 64 * 1024 };
static unsigned char port_room[port_buffer_bytes];
char port_network[sizeof(c_lifecycle_network)] __asm__("?g_network_runtime_objects@@3Vc_lifecycle_network@@A");
char port_heap[sizeof(s_network_heap_globals)] __asm__("?g_network_heap@@3Us_network_heap_globals@@A");

void __stdcall network_observer_dispose_connections(void *) {}

/* Return true if this byte lies within the virtual table pointer at the given offset. */
static constexpr bool port_in_pointer(int byte_index, int offset)
{
	return byte_index >= offset && byte_index < offset + sizeof(void *);
}
static_assert(!port_in_pointer(0, 1) && port_in_pointer(1, 1) &&
	port_in_pointer(sizeof(void *), 1) && !port_in_pointer(1 + sizeof(void *), 1),
	"only the bytes of the pointer may change");

static void port_test(void)
{
	int const entity_store = offsetof(s_simulation_distribution_dispatchers, entity_database_vtable);
	int const event_dispatcher = offsetof(s_simulation_distribution_dispatchers, event_dispatcher_vtable);
	int changed = 0;

	memset(port_room, 0xcd, sizeof(port_room));
	g_simulation_distribution = (s_simulation_distribution_dispatchers *)port_room;
	network_memory_dispose();

	for (int i = 0; i < (int)sizeof(port_room); i++)
	{
		changed += port_room[i] != 0xcd && !port_in_pointer(i, entity_store) && !port_in_pointer(i, event_dispatcher);
	}
	printf("%d bytes changed beside the two tables\n", changed);
	port_check(*(long *)&port_room[entity_store] != (long)0xcdcdcdcd &&
		*(long *)&port_room[event_dispatcher] != (long)0xcdcdcdcd &&
		!g_simulation_distribution, "both tables are put back and the object is let go");
	port_check(!changed, "and nothing else in it changes");
}
