/* These factories create the collision agent for a multisphere and a triangle, in either body order.
   The agent caches measures of the triangle's edges and area for its distance tests. */

#ifndef HAVOK_MULTISPHERE_TRIANGLE_CREATION_H
#define HAVOK_MULTISPHERE_TRIANGLE_CREATION_H

class c_havok_multisphere_triangle_agent;
struct s_havok_transform_agent_side;
struct s_havok_multisphere_triangle_corners;
struct s_havok_transform_factory_table;
class c_havok_triangle_multisphere_agent;
class c_havok_shape_type_view;

/* Create the collision agent for a multisphere and a triangle in either body order.
   Both factories use only triangle_body and manager. triangle_body points to a body, whose first word is the
   address of the triangle shape. manager is the address of the pair's contact manager.
   The new agent starts without contacts. */
c_havok_multisphere_triangle_agent *__cdecl havok_multisphere_triangle_agent_create(
	s_havok_transform_agent_side const *multisphere_body,
	s_havok_multisphere_triangle_corners const **triangle_body,
	s_havok_transform_factory_table **dispatcher, long manager);
c_havok_triangle_multisphere_agent *__cdecl havok_triangle_multisphere_agent_create(
	s_havok_multisphere_triangle_corners const **triangle_body, c_havok_shape_type_view **multisphere_body,
	s_havok_transform_factory_table **dispatcher, long manager);

#endif
