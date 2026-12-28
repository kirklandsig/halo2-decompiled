/* Testing points and segments against spheres, cylinders and prisms. The builders in
   collision_shape_construction.h collect such shapes from the level and the objects near a query. */

#ifndef COLLISION_SHAPE_TESTS_H
#define COLLISION_SHAPE_TESTS_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

enum
{
	k_prism_vertex_limit = 8,
	k_prism_projection_side_count = 2,
	k_collision_shape_array_count = 3,
	k_maximum_collision_shapes = 256
};

/* The source of a shape, copied into the test result. bsp_key tells which of the object's collision trees
   (BSPs) it comes from. Level geometry, including instances, uses NONE for object_index and bsp_key. A biped's
   capsule has an object but no BSP or surface. breakable_index selects the surface's bit in the mask of
   breakable surfaces that are still intact. The biped capsule uses 0xff. */
struct s_shape_header
{
	long object_index;
	long bsp_key;
	long surface_index;
	byte surface_flags; /* k_surface_breakable_flag and the other surface flags in collision_flags.h */
	byte breakable_index;
	short material_index;
};

/* A segment (origin and vector) with a radius. The tests treat it as a cylinder with flat ends; where round
   ends are needed, the collection holds spheres for them. */
struct s_cylinder_shape
{
	s_shape_header header;
	point3f origin;
	union
	{
		vector3f vector;
		struct { real axis_x, axis_y, axis_z; }; /* The capsule builder writes each component separately. */
	};
	real radius;
};

/* A sphere in the collection can also cap a cylinder to form a capsule. */
struct s_sphere_shape
{
	s_shape_header header;
	point3f center;
	real radius;
};

/* A prism extends a convex polygon along the plane normal by thickness.
   The projected vertices in points must run counterclockwise. axis is the coordinate left out
   of the projection. side is 1 if the normal's component along that axis is positive, otherwise 0. */
struct s_prism_shape
{
	s_shape_header header;
	plane3f plane;
	real thickness;
	short axis;
	byte side;
	byte padding;
	long point_count;
	point2f points[k_prism_vertex_limit];
};

/* The shapes near a query, listed by kind. The builders use the named counts and the tests index the same
   counts by shape type (e_collision_shape_type in collision_queries.h). */
struct s_collision_shape_collection
{
	union
	{
		short counts[k_collision_shape_array_count];
		struct
		{
			short sphere_count;
			short cylinder_count;
			short prism_count;
		};
	};
	byte unknown06[2];
	s_sphere_shape spheres[k_maximum_collision_shapes];
	s_cylinder_shape cylinders[k_maximum_collision_shapes];
	s_prism_shape prisms[k_maximum_collision_shapes];
};

/* Where a segment hits. The test copies the nearest qualifying shape's header and gives the hit position and plane.
   A cylinder uses a radial normal even at an end. Near the axis the normal defaults to positive X.
   A prism gives its outer plane even at a side. */
struct s_ray_shape_result
{
	s_shape_header header;
	real time; /* fraction of the displacement */
	point3f position;
	plane3f plane;
};

CHECK_SIZE(s_shape_header, 0x10);
CHECK_SIZE(s_sphere_shape, 0x20);
CHECK_SIZE(s_cylinder_shape, 0x2c);
CHECK_SIZE(s_prism_shape, 0x6c);
CHECK_SIZE(s_collision_shape_collection, 0xb808);

struct s_shape_result;

/* Returns true if the point lies inside a shape and writes the header, depth and plane of the deepest hit.
   Depth measures the distance to the sphere's surface, the cylinder's curved side or the prism's outer face.
   Within 0.0001 world units of the cylinder's axis, the test uses the full radius as the depth
   and points the normal straight up.
   A cylinder's flat ends and a prism's sides and base affect whether the point is inside but do not
   limit its depth.
   Equal depths favor the first shape tested, in sphere, cylinder, then prism order. Returns false and
   leaves the result untouched if the point is outside all shapes.
   The caller supplies space for the full s_shape_result defined in collision_shape_tests.cpp. */
bool __fastcall collision_find_deepest_penetration(
	s_collision_shape_collection const *shapes, point3f const *point, s_shape_result *result);

/* Finds the nearest shape on the way from start to start + direction, and returns whether there is one. Only a
   hit whose normal has a dot product below -0.0001 with that displacement counts, including one at time zero.
   A miss writes time 1 and the endpoint, leaving the header and plane untouched. */
bool __fastcall collision_trace_shapes(
	s_collision_shape_collection const *shapes, point3f const *start, vector3f const *direction,
	s_ray_shape_result *result);

#endif
