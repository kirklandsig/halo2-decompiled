/* The multiray agent takes the rays first, even when the caller asks for closest points in reverse order. */

#ifndef HAVOK_MULTIRAY_CONVEX_CREATION_H
#define HAVOK_MULTIRAY_CONVEX_CREATION_H

class c_havok_multiray_convex_agent;
struct s_havok_multiray_body;
class c_havok_transform_type_view;
struct s_havok_transform_factory_table;

c_havok_multiray_convex_agent *__cdecl havok_multiray_convex_agent_create(
	s_havok_multiray_body const *description, c_havok_transform_type_view **other,
	s_havok_transform_factory_table **dispatcher, long manager);

#endif
