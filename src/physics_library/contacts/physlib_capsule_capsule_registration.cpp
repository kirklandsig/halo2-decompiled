// @flags /O2 /GL-
// Registering the functions that handle a pair of two capsules with the collision dispatcher.
#include "physlib_agent_table.h"
#include "physlib_shape_type_names.h"
#include "physlib_capsule_capsule_registration.h"
#include "physlib_capsule_capsule_contacts.h"
#include "physlib_capsule_capsule_queries.h"
#include "physlib_pair_linear_cast.h"

// Registers the handlers for a pair of capsules with the collision dispatcher.
// The linear cast uses the shared pair routine, which calls the registered closest points handler
// at each step of the sweep.
// @retail 0x2f42b0
void __cdecl physlib_capsule_capsule_agent_register(s_physlib_collision_dispatcher *table)
{
	s_physlib_agent_callbacks handlers;
	handlers.handler[_physlib_agent_handler_create] = (s_physlib_agent_callback)physlib_capsule_capsule_agent_create;
	handlers.handler[_physlib_agent_handler_penetrations] =
		(s_physlib_agent_callback)physlib_capsule_capsule_penetrations;
	handlers.handler[_physlib_agent_handler_closest_points] = (s_physlib_agent_callback)physlib_capsule_capsule_closest_points;
	handlers.handler[_physlib_agent_handler_linear_cast] = (s_physlib_agent_callback)physlib_pair_linear_cast;
	table->physlib_agent_table_register_pair(&handlers, _physlib_shape_type_capsule, _physlib_shape_type_capsule);
}
