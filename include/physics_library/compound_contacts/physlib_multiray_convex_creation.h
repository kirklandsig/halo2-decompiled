/* Create a collision agent with one inactive contact slot per ray. The agent keeps the contact manager.
   Construction uses only the multiray body's ray count and ignores the convex body and collision input.
   The caller passes the collision input through the address of its first field, the dispatcher pointer. */

#ifndef PHYSLIB_MULTIRAY_CONVEX_CREATION_H
#define PHYSLIB_MULTIRAY_CONVEX_CREATION_H

class c_physlib_multiray_convex_agent;
struct s_physlib_multiray_body;
class c_physlib_shape_type_view;
struct s_physlib_transform_factory_table;

c_physlib_multiray_convex_agent *__cdecl physlib_multiray_convex_agent_create(
	s_physlib_multiray_body const *multiray_body, c_physlib_shape_type_view **convex_body,
	s_physlib_transform_factory_table **collision_input, long contact_manager);

#endif
