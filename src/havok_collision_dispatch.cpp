// @flags /O2 /Gr
// Havok (third-party physics library): telling the collision dispatcher which routines handle each pair of
// shape types.
#include "base_definitions.h"
#include "havok_components.h"
#include "havok_agent_table.h"
void __cdecl havok_register_default_alternate_types(s_havok_collision_dispatcher *dispatcher);
void __cdecl havok_wrapped_child_agent_register(s_havok_collision_dispatcher *dispatcher);
void __cdecl havok_bounding_volume_agent_register(s_havok_collision_dispatcher *dispatcher);
void __cdecl havok_multisphere_agent_register(s_havok_collision_dispatcher *dispatcher);
void __cdecl havok_tree_agent_register(s_havok_collision_dispatcher *dispatcher);
void __cdecl havok_mopp_agent_register(s_havok_collision_dispatcher *dispatcher);
void __cdecl havok_collection_agent_register(s_havok_collision_dispatcher *dispatcher);
void __cdecl havok_transform_agent_register(s_havok_collision_dispatcher *dispatcher);
void __cdecl havok_phantom_agent_register(s_havok_collision_dispatcher *dispatcher);
void __cdecl havok_shape_list_agent_register(s_havok_collision_dispatcher *dispatcher);
void __cdecl havok_convex_agent_register(s_havok_collision_dispatcher *dispatcher);
void __cdecl havok_box_box_agent_register(s_havok_collision_dispatcher *dispatcher);
void __cdecl havok_sphere_sphere_agent_register(s_havok_collision_dispatcher *dispatcher);
void __cdecl havok_sphere_capsule_agent_register(s_havok_collision_dispatcher *dispatcher);
void __cdecl havok_sphere_triangle_agent_register(s_havok_collision_dispatcher *dispatcher);
void __cdecl havok_sphere_box_agent_register(s_havok_collision_dispatcher *dispatcher);
void __cdecl havok_capsule_capsule_agent_register(s_havok_collision_dispatcher *dispatcher);
void __cdecl havok_capsule_triangle_agent_register(s_havok_collision_dispatcher *dispatcher);
void __cdecl havok_multisphere_triangle_agent_register(s_havok_collision_dispatcher *dispatcher);
void __cdecl havok_multiray_convex_agent_register(s_havok_collision_dispatcher *dispatcher);
void __cdecl havok_convex_welder_register(s_havok_collision_dispatcher *dispatcher);
void __cdecl havok_sphere_welder_register(s_havok_collision_dispatcher *dispatcher);
void __cdecl havok_swept_pair_register(s_havok_collision_dispatcher *dispatcher);

// Whether bodies may get swept shapes (type 0x17), which need routines of their own. Nothing turns it off.
byte g_havok_swept_collision_enabled = 1;

// First says which shape types are handled as others, then registers the collision agents. Type 0x18 is
// handled as type 1, convex. A later agent replaces the earlier ones for the same pair, so the order counts.
// The dispatcher's check that no more special agent is replaced is off for the tree and collection agents.
// @retail 0x1c3a40
void havok_register_collision_agents(s_havok_collision_dispatcher *dispatcher)
{
 dispatcher->havok_dispatcher_add_alternate_type(0x18, 1);
 havok_register_default_alternate_types(dispatcher);
 havok_wrapped_child_agent_register(dispatcher);
 havok_bounding_volume_agent_register(dispatcher);
 havok_multisphere_agent_register(dispatcher);
 dispatcher->havok_agent_table_check_overrides(s_havok_agent_override_check(0));
 havok_tree_agent_register(dispatcher);
 dispatcher->havok_agent_table_check_overrides(s_havok_agent_override_check(1));
 havok_mopp_agent_register(dispatcher);
 dispatcher->havok_agent_table_check_overrides(s_havok_agent_override_check(0));
 havok_collection_agent_register(dispatcher);
 dispatcher->havok_agent_table_check_overrides(s_havok_agent_override_check(1));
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
 if (g_havok_swept_collision_enabled) havok_swept_pair_register(dispatcher);
}
