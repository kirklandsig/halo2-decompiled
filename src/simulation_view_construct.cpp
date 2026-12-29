// @flags /O2 /Gr
/* Prepares the memory of a simulation view, which stands for one remote machine of a network game. */

#include "link_connection.h"
#include <string.h>
#include "simulation_view_construct.h"

/* The constructor leaves the fields marked unknown untouched. See c_simulation_view in simulation_view_records.h
   for the full layout. The fields from is_callback_initialized through is_established form the view's
   s_connection_callback, which holds the close callback and packet handlers. */
struct s_simulation_view_initial_fields
{
	byte unknown00[0x44];
	bool is_callback_initialized;
	byte unknown45[3];
	long callback_context;
	long close_callback;
	long handler_count;
	byte handlers[sizeof(((s_connection_callback *)0)->handlers)];
	bool is_callback_active;
	bool is_established;
	byte unknown76[0x9c - 0x76];
	long join_queue_size;
	byte *join_queue_data;
};
CHECK_OFFSET(s_simulation_view_initial_fields, handlers, 0x54);
CHECK_OFFSET(s_simulation_view_initial_fields, is_established, 0x75);
CHECK_OFFSET(s_simulation_view_initial_fields, join_queue_size, 0x9c);

// Clears the callback, marks the view unestablished and leaves it without a join queue. is_callback_active keeps
// its old value until the view gets a connection.
// @retail 0x81550
void simulation_view_construct(s_simulation_view_initial_fields *fields)
{
	fields->is_callback_initialized = false;
	fields->callback_context = 0;
	fields->close_callback = 0;
	fields->handler_count = 0;
	memset(fields->handlers, 0, sizeof(fields->handlers));
	fields->is_established = false;
	fields->join_queue_size = 0;
	fields->join_queue_data = 0;
}
