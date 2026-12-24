#include "base_definitions.h"
#include "havok_components.h"
// @flags /O2 /Gr
#include "agent_table_2e5d50.h"
void __cdecl havok_register_default_alternate_types(s_havok_collision_dispatcher *arg_0);
void __cdecl havok_wrapped_child_agent_register(s_havok_collision_dispatcher *arg_0);
void __cdecl havok_bounding_volume_agent_register(s_havok_collision_dispatcher *arg_0);
void __cdecl havok_multisphere_agent_register(s_havok_collision_dispatcher *arg_0);
void __cdecl havok_tree_agent_register(s_havok_collision_dispatcher *arg_0);
void __cdecl havok_mopp_agent_register(s_havok_collision_dispatcher *arg_0);
void __cdecl havok_collection_agent_register(s_havok_collision_dispatcher *arg_0);
void __cdecl havok_transform_agent_register(s_havok_collision_dispatcher *arg_0);
void __cdecl havok_phantom_agent_register(s_havok_collision_dispatcher *arg_0);
void __cdecl havok_shape_list_agent_register(s_havok_collision_dispatcher *arg_0);
void __cdecl havok_convex_agent_register(s_havok_collision_dispatcher *arg_0);
void __cdecl havok_box_box_agent_register(s_havok_collision_dispatcher *arg_0);
void __cdecl havok_sphere_sphere_agent_register(s_havok_collision_dispatcher *arg_0);
void __cdecl havok_sphere_capsule_agent_register(s_havok_collision_dispatcher *arg_0);
void __cdecl havok_sphere_triangle_agent_register(s_havok_collision_dispatcher *arg_0);
void __cdecl havok_sphere_box_agent_register(s_havok_collision_dispatcher *arg_0);
void __cdecl havok_capsule_capsule_agent_register(s_havok_collision_dispatcher *arg_0);
void __cdecl havok_capsule_triangle_agent_register(s_havok_collision_dispatcher *arg_0);
void __cdecl havok_multisphere_triangle_agent_register(s_havok_collision_dispatcher *arg_0);
void __cdecl havok_multiray_convex_agent_register(s_havok_collision_dispatcher *arg_0);
void __cdecl havok_convex_welder_register(s_havok_collision_dispatcher *arg_0);
void __cdecl havok_sphere_welder_register(s_havok_collision_dispatcher *arg_0);
void __cdecl havok_swept_pair_register(s_havok_collision_dispatcher *arg_0);

byte g_havok_swept_collision_enabled = 1;

// Installs fallback shape types and the collision routines for each supported pair.
// @retail 0x1c3a40
void havok_register_collision_agents(s_havok_collision_dispatcher *arg_0)
{
 arg_0->havok_dispatcher_add_alternate_type(0x18, 1);
 havok_register_default_alternate_types(arg_0);
 havok_wrapped_child_agent_register(arg_0);
 havok_bounding_volume_agent_register(arg_0);
 havok_multisphere_agent_register(arg_0);
 arg_0->havok_agent_table_check_overrides(s_havok_agent_override_check(0));
 havok_tree_agent_register(arg_0);
 arg_0->havok_agent_table_check_overrides(s_havok_agent_override_check(1));
 havok_mopp_agent_register(arg_0);
 arg_0->havok_agent_table_check_overrides(s_havok_agent_override_check(0));
 havok_collection_agent_register(arg_0);
 arg_0->havok_agent_table_check_overrides(s_havok_agent_override_check(1));
 havok_transform_agent_register(arg_0);
 havok_phantom_agent_register(arg_0);
 havok_shape_list_agent_register(arg_0);
 havok_convex_agent_register(arg_0);
 havok_box_box_agent_register(arg_0);
 havok_sphere_sphere_agent_register(arg_0);
 havok_sphere_capsule_agent_register(arg_0);
 havok_sphere_triangle_agent_register(arg_0);
 havok_sphere_box_agent_register(arg_0);
 havok_capsule_capsule_agent_register(arg_0);
 havok_capsule_triangle_agent_register(arg_0);
 havok_multisphere_triangle_agent_register(arg_0);
 havok_multiray_convex_agent_register(arg_0);
 havok_convex_welder_register(arg_0);
 havok_sphere_welder_register(arg_0);
 if (g_havok_swept_collision_enabled) havok_swept_pair_register(arg_0);
}
