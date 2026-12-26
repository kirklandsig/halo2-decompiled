// @flags /O2 /GL-
// Havok (third-party physics library): registering the functions that handle a pair of two capsules with
// the collision dispatcher.
#include "havok_agent_table.h"
#include "havok_capsule_capsule_registration.h"
#include "havok_capsule_capsule_contacts.h"
#include "havok_capsule_capsule_queries.h"
#include "havok_pair_linear_cast.h"

enum
{
	_havok_shape_kind_capsule = 7
};

enum
{
	_havok_agent_handler_create = 0,
	_havok_agent_handler_penetrations = 1,
	_havok_agent_handler_closest_points = 2,
	_havok_agent_handler_linear_cast = 3
};

// The linear cast uses the shared pair routine, which calls the registered closest points handler
// at each step of the sweep.
// @retail 0x2f42b0
void __cdecl havok_capsule_capsule_agent_register(s_havok_collision_dispatcher *table)
{
	s_havok_agent_callbacks handlers;
	handlers.handler[_havok_agent_handler_create] = (s_havok_agent_callback)havok_capsule_capsule_agent_create;
	handlers.handler[_havok_agent_handler_penetrations] = (s_havok_agent_callback)havok_capsule_capsule_penetrations;
	handlers.handler[_havok_agent_handler_closest_points] = (s_havok_agent_callback)havok_capsule_capsule_closest_points;
	handlers.handler[_havok_agent_handler_linear_cast] = (s_havok_agent_callback)havok_pair_linear_cast;
	table->havok_agent_table_register_pair(&handlers, _havok_shape_kind_capsule, _havok_shape_kind_capsule);
}
