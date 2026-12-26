/* Where a collision trace started and ended, what it struck and which surface it found. */

#ifndef COLLISION_RESULT_H
#define COLLISION_RESULT_H

#include "base_definitions.h"
#include "collision_flags.h"
#include "real_math_types.h"
#include "object_queries.h"
#include "layout_checks.h"

enum { k_bsp_surface_flag_bytes = 2 };

/* A line query fills this record. Only a hit supplies a plane and material. A closer hit in
   a cluster can shorten the segment without changing the last level leaf recorded.
   A missing leaf or cluster is NONE. bsp_index still identifies the loaded structure, if any.
   Items read two indices as shorts in items.cpp. Projectiles overlay the normal and plane in projectiles.cpp.
   s_biped_ground_collision reads the BSP key as signed and names the surface slot separately.
   s_decal_placement copies t and each cluster and BSP pair as whole longs. */
struct s_collision_test_result
{
	long type; /* e_collision_hit */
	real t; /* fraction along the segment, 1 on a miss */
	point3f point; /* world-space hit or endpoint, possibly nudged off the line by the adjustment flag */
	s_location start_location;
	s_location end_location;
	short material_type; /* material type looked up from the surface, or supplied by a fog plane */
	byte unknown26[2];
	plane3f plane;
	/* Only the index matching the hit type is set. The others are NONE. */
	long fog_plane_index;
	long geometry_instance_index;
	long struck_object_index;
	/* Only object hits identify a model region and node. */
	short region_index;
	short node_index;
	dword bsp_key; /* packed key from s_collision_model_walk for an object hit */
	/* The following fields belong to level, instance and object hits. A fog hit leaves them untouched. */
	long bsp_surface_reference[k_bsp_link_count]; /* leaf, surface and oriented plane */
	byte bsp_surface_flags[k_bsp_surface_flag_bytes]; /* surface flags followed by the breakable index */
	short bsp_material_index;
};

CHECK_SIZE(s_location, 0x8);
CHECK_SIZE(s_collision_test_result, 0x5c);
CHECK_OFFSET(s_collision_test_result, type, 0x0);
CHECK_OFFSET(s_collision_test_result, t, 4);
CHECK_OFFSET(s_collision_test_result, point, 0x8);
CHECK_OFFSET(s_collision_test_result, material_type, 0x24);
CHECK_OFFSET(s_collision_test_result, plane.n, 0x28);
CHECK_OFFSET(s_collision_test_result, struck_object_index, 0x40);
CHECK_OFFSET(s_collision_test_result, region_index, 0x44);
CHECK_OFFSET(s_collision_test_result, node_index, 0x46);
CHECK_OFFSET(s_collision_test_result, bsp_key, 0x48);

/* These searches keep the result inside a record of its own to match the original's code. */
struct s_collision_trace_buffer
{
	s_collision_test_result result;
};

#endif
