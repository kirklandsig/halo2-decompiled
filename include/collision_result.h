#ifndef COLLISION_RESULT_H
#define COLLISION_RESULT_H

#include "base_definitions.h"
#include "real_math_types.h"
#include <stddef.h>

/* where a point is: the leaf, the cluster and the structure */
struct s_collision_location
{
	long leaf_index;
	short cluster_index;
	short bsp_index;
};

/* The result of a query. type is what was hit: 0 nothing, 1 the level, 2 a fog plane, 3 an instance of the
   level's geometry, 4 an object. t is the fraction of the line. instance_index is the fog plane that was hit,
   and geometry_instance_index the instance; the indices of what was not hit are NONE. For an object,
   hit_region_index holds the region and the node as shorts and then the packed key of the BSP.
   bsp_surface_reference holds the leaf, the surface and the plane index, bsp_surface_flags the surface's
   flags and its breakable surface number, and bsp_surface_index its material. */
struct s_collision_test_result
{
	long type;
	real t;
	point3f point;
	s_collision_location start_location;
	s_collision_location end_location;
	short material_type;
	byte unknown26[2];
	plane3f plane;
	long instance_index;
	long geometry_instance_index;
	long struck_object_index;
	union
	{
		byte hit_region_index[0x4c - 0x44];
		struct { short region_index, node_index; };
	};
	long bsp_surface_reference[3];
	byte bsp_surface_flags[2];
	short bsp_surface_index;
};

typedef char assert_collision_location_size[(sizeof(s_collision_location) == 0x8) ? 1 : -1];
typedef char assert_collision_test_result_size[(sizeof(s_collision_test_result) == 0x5c) ? 1 : -1];
typedef char assert_collision_test_result_type[(offsetof(s_collision_test_result, type) == 0x0) ? 1 : -1];
typedef char assert_collision_test_result_point[(offsetof(s_collision_test_result, point) == 0x8) ? 1 : -1];
typedef char assert_collision_test_result_material_type[(offsetof(s_collision_test_result, material_type) == 0x24) ? 1 : -1];
typedef char assert_collision_test_result_plane_n[(offsetof(s_collision_test_result, plane.n) == 0x28) ? 1 : -1];
typedef char assert_collision_test_result_struck_object_index[(offsetof(s_collision_test_result, struck_object_index) == 0x40) ? 1 : -1];
typedef char assert_collision_test_result_node_index[(offsetof(s_collision_test_result, node_index) == 0x46) ? 1 : -1];

#endif
