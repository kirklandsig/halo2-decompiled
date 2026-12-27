/* Create a collision agent with one inactive contact slot per ray. The agent keeps the contact manager.
   Construction uses only the multiray body's ray count and ignores the convex body and collision input.
   The caller passes the collision input through the address of its first field, the dispatcher pointer. */

#ifndef HAVOK_MULTIRAY_CONVEX_CREATION_H
#define HAVOK_MULTIRAY_CONVEX_CREATION_H

class c_havok_multiray_convex_agent;
struct s_havok_multiray_body;
class c_havok_transform_type_view;
struct s_havok_transform_factory_table;

c_havok_multiray_convex_agent *__cdecl havok_multiray_convex_agent_create(
	s_havok_multiray_body const *multiray_body, c_havok_transform_type_view **convex_body,
	s_havok_transform_factory_table **collision_input, long contact_manager);

#endif
