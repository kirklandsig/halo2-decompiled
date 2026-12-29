// @flags /O2 /Gr
// The Havok collision dispatcher selects routines by the two shape types. One routine creates an agent
// to test the pair for contacts. The other three test for penetrations, closest points and hits along a path.
#include "base_definitions.h"
#include "havok_shape_type_names.h"
#include "havok_components.h"
#include "havok_agent_table.h"

#include "havok_collision_dispatch.h"
#include "havok_dispatcher_type_hierarchy.h"
#include "havok_wrapped_child_agent.h"
#include "havok_bounding_volume_registration.h"
#include "havok_multisphere_registration.h"
#include "havok_tree_agent.h"
#include "havok_mopp_registration.h"
#include "havok_collection_swapped_agent.h"
#include "havok_transform_registration.h"
#include "havok_phantom_agent.h"
#include "havok_shape_list_registration.h"
#include "havok_convex_agent_registration.h"
#include "havok_box_box_registration.h"
#include "havok_sphere_sphere_penetrations.h"
#include "havok_sphere_capsule_registration.h"
#include "havok_sphere_triangle_registration.h"
#include "havok_sphere_box_registration.h"
#include "havok_capsule_capsule_registration.h"
#include "havok_capsule_triangle_registration.h"
#include "havok_multisphere_triangle_registration.h"
#include "havok_multiray_convex_registration.h"
#include "havok_convex_welder_registration.h"
#include "havok_sphere_welder_registration.h"
#include "havok_swept_pair_queries.h"

// Whether bodies may get swept shapes (type 0x17), which need routines of their own. Nothing turns it off.
byte g_havok_swept_collision_enabled = true;

// Sets up alternate shape types and registers the game's collision agents with the dispatcher.
// The last registration for a pair wins. Override checks only produce warnings and are off
// for the tree and collection agents.
// @retail 0x1c3a40
void havok_register_collision_agents(s_havok_collision_dispatcher *dispatcher)
{
	dispatcher->havok_dispatcher_add_alternate_type(_havok_shape_type_surface, _havok_shape_type_convex);
	havok_register_default_alternate_types(dispatcher);
	havok_wrapped_child_agent_register(dispatcher);
	havok_bounding_volume_agent_register(dispatcher);
	havok_multisphere_agent_register(dispatcher);
	dispatcher->havok_agent_table_check_overrides(s_havok_agent_override_check(false));
	havok_tree_agent_register(dispatcher);
	dispatcher->havok_agent_table_check_overrides(s_havok_agent_override_check(true));
	havok_mopp_agent_register(dispatcher);
	dispatcher->havok_agent_table_check_overrides(s_havok_agent_override_check(false));
	havok_collection_agent_register(dispatcher);
	dispatcher->havok_agent_table_check_overrides(s_havok_agent_override_check(true));
	havok_transform_agent_register(dispatcher);
	havok_phantom_agent_register(dispatcher);
	havok_shape_list_agent_register(dispatcher);
	havok_convex_agent_register(dispatcher);
	havok_box_box_agent_register(dispatcher);
	havok_sphere_sphere_agent_register(dispatcher);
	havok_sphere_capsule_agent_register(dispatcher);
	havok_sphere_triangle_agent_register(dispatcher);
	havok_sphere_box_agent_register(dispatcher);
	havok_capsule_capsule_agent_register(dispatcher);
	havok_capsule_triangle_agent_register(dispatcher);
	havok_multisphere_triangle_agent_register(dispatcher);
	havok_multiray_convex_agent_register(dispatcher);
	havok_convex_welder_register(dispatcher);
	havok_sphere_welder_register(dispatcher);
	if (g_havok_swept_collision_enabled)
	{
		havok_swept_pair_register(dispatcher);
	}
}
