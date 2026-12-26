// @flags /O2 /Gr
/* Prepares the memory of a simulation view, which stands for one remote machine of a network game. */

#include "link_connection.h"
#include <string.h>
#include "simulation_view_construct.h"

/* Only the callback, establishment and ring buffer fields of c_simulation_view are cleared here. */
struct s_simulation_view_initial_fields
{
	byte unknown00[0x44];
	bool is_callback_initialized;
	byte unknown45[3];
	long callback_context;
	long close_callback;
	long handler_count;
	byte handlers[sizeof(((s_connection_callback *)0)->handlers)];
	byte unknown74;
	bool is_established;
	byte unknown76[0x9c - 0x76];
	long ring_capacity;
	long ring_storage;
};
CHECK_OFFSET(s_simulation_view_initial_fields, handlers, 0x54);
CHECK_OFFSET(s_simulation_view_initial_fields, is_established, 0x75);
CHECK_OFFSET(s_simulation_view_initial_fields, ring_capacity, 0x9c);

// @retail 0x81550
void simulation_view_construct(s_simulation_view_initial_fields *fields)
{
	fields->is_callback_initialized = false;
	fields->callback_context = 0;
	fields->close_callback = 0;
	fields->handler_count = 0;
	memset(fields->handlers, 0, sizeof(fields->handlers));
	fields->is_established = false;
	fields->ring_capacity = 0;
	fields->ring_storage = 0;
}
