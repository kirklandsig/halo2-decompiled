// @flags /O2 /GL- /GX
// The collision dispatcher handles both orders of a convex shape (type 1) and a multiray shape (type 12).
#include "havok_multiray_agents.h"
#include "havok_shape_type_names.h"
#include "havok_agent_table.h"
#include "havok_multiray_convex_registration.h"
#include "game_subsystem_callbacks.h"
#include "havok_multiray_convex_queries.h"
#include "havok_multiray_convex_creation.h"
#include "havok_pair_linear_cast.h"

enum
{

	_agent_handler_create = 0,
	_agent_handler_penetrations,
	_agent_handler_closest_points,
	_agent_handler_linear_cast
};

// @retail 0x2f9660
c_havok_multiray_convex_agent *__cdecl havok_convex_multiray_agent_create(c_havok_transform_type_view **convex_body, s_havok_multiray_body const *multiray_body, s_havok_transform_factory_table **dispatcher, long contact_manager)
{
	return new c_havok_convex_multiray_agent(convex_body, multiray_body, dispatcher, contact_manager);
}

struct s_havok_transform_factory_table;
struct s_havok_multiray_body;
class c_havok_transform_agent_base;
class c_havok_transform_type_view;
c_havok_multiray_convex_agent *__cdecl havok_convex_multiray_agent_create(c_havok_transform_type_view **other, s_havok_multiray_body const *description, s_havok_transform_factory_table **dispatcher, long manager);

// Both orders leave the penetration query empty. Only the convex-first order needs to reverse the cast.
// @retail 0x2f96d0
void __cdecl havok_multiray_convex_agent_register(s_havok_collision_dispatcher *dispatcher)
{
	s_havok_agent_callbacks handlers;
	handlers.handler[_agent_handler_create] = (s_havok_agent_callback)havok_convex_multiray_agent_create;
	handlers.handler[_agent_handler_penetrations] = (s_havok_agent_callback)callback_empty;
	handlers.handler[_agent_handler_closest_points] = (s_havok_agent_callback)havok_convex_multiray_closest_points;
	handlers.handler[_agent_handler_linear_cast] = (s_havok_agent_callback)havok_convex_multiray_linear_cast;
	dispatcher->havok_agent_table_register_pair(&handlers, _havok_shape_type_convex, _havok_shape_type_multiray);
	handlers.handler[_agent_handler_create] = (s_havok_agent_callback)havok_multiray_convex_agent_create;
	handlers.handler[_agent_handler_penetrations] = (s_havok_agent_callback)callback_empty;
	handlers.handler[_agent_handler_closest_points] = (s_havok_agent_callback)havok_multiray_convex_closest_points;
	handlers.handler[_agent_handler_linear_cast] = (s_havok_agent_callback)havok_pair_linear_cast;
	dispatcher->havok_agent_table_register_pair(&handlers, _havok_shape_type_multiray, _havok_shape_type_convex);
}
