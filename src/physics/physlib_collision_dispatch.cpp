// @flags /O2 /Gr
// The collision dispatcher of the physics library selects routines by the two shape types. One routine creates an agent
// to test the pair for contacts. The other three test for penetrations, closest points and hits along a path.
#include "base_definitions.h"
#include "physlib_shape_type_names.h"
#include "physlib_components.h"
#include "physlib_agent_table.h"

#include "physlib_collision_dispatch.h"
#include "physlib_dispatcher_type_hierarchy.h"
#include "physlib_wrapped_child_agent.h"
#include "physlib_bounding_volume_registration.h"
#include "physlib_multisphere_registration.h"
#include "physlib_tree_agent.h"
#include "physlib_mopp_registration.h"
#include "physlib_collection_swapped_agent.h"
#include "physlib_transform_registration.h"
#include "physlib_phantom_agent.h"
#include "physlib_shape_list_registration.h"
#include "physlib_convex_agent_registration.h"
#include "physlib_box_box_registration.h"
#include "physlib_sphere_sphere_penetrations.h"
#include "physlib_sphere_capsule_registration.h"
#include "physlib_sphere_triangle_registration.h"
#include "physlib_sphere_box_registration.h"
#include "physlib_capsule_capsule_registration.h"
#include "physlib_capsule_triangle_registration.h"
#include "physlib_multisphere_triangle_registration.h"
#include "physlib_multiray_convex_registration.h"
#include "physlib_convex_welder_registration.h"
#include "physlib_sphere_welder_registration.h"
#include "physlib_swept_pair_queries.h"

// Whether bodies may get swept shapes (type 0x17), which need routines of their own. Nothing turns it off.
byte g_physlib_swept_collision_enabled = true;

// Sets up alternate shape types and registers the game's collision agents with the dispatcher.
// The last registration for a pair wins. Override checks only produce warnings and are off
// for the tree and collection agents.
// @retail 0x1c3a40
void physlib_register_collision_agents(s_physlib_collision_dispatcher *dispatcher)
{
	dispatcher->physlib_dispatcher_add_alternate_type(_physlib_shape_type_surface, _physlib_shape_type_convex);
	physlib_register_default_alternate_types(dispatcher);
	physlib_wrapped_child_agent_register(dispatcher);
	physlib_bounding_volume_agent_register(dispatcher);
	physlib_multisphere_agent_register(dispatcher);
	dispatcher->physlib_agent_table_check_overrides(s_physlib_agent_override_check(false));
	physlib_tree_agent_register(dispatcher);
	dispatcher->physlib_agent_table_check_overrides(s_physlib_agent_override_check(true));
	physlib_mopp_agent_register(dispatcher);
	dispatcher->physlib_agent_table_check_overrides(s_physlib_agent_override_check(false));
	physlib_collection_agent_register(dispatcher);
	dispatcher->physlib_agent_table_check_overrides(s_physlib_agent_override_check(true));
	physlib_transform_agent_register(dispatcher);
	physlib_phantom_agent_register(dispatcher);
	physlib_shape_list_agent_register(dispatcher);
	physlib_convex_agent_register(dispatcher);
	physlib_box_box_agent_register(dispatcher);
	physlib_sphere_sphere_agent_register(dispatcher);
	physlib_sphere_capsule_agent_register(dispatcher);
	physlib_sphere_triangle_agent_register(dispatcher);
	physlib_sphere_box_agent_register(dispatcher);
	physlib_capsule_capsule_agent_register(dispatcher);
	physlib_capsule_triangle_agent_register(dispatcher);
	physlib_multisphere_triangle_agent_register(dispatcher);
	physlib_multiray_convex_agent_register(dispatcher);
	physlib_convex_welder_register(dispatcher);
	physlib_sphere_welder_register(dispatcher);
	if (g_physlib_swept_collision_enabled)
	{
		physlib_swept_pair_register(dispatcher);
	}
}
