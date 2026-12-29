// @flags /O2 /GL-
// Finds the pieces of a geometry that a sphere or a volume bounded by planes may touch, for the renderer.
// The geometry's visibility tree gives the answer. A leaf stands for one piece, a part or a subpart.
// The queries test the boxes of the tree's branches.
// Start with physlib_tree_collect_in_planes or physlib_tree_collect_in_sphere. Each prepares the box test
// for a walk of the tree in physlib_bounds_tree_volume_queries.cpp.
// One list receives individual leaf indices. The other receives pairs of first and last
// leaf indices for branches wholly inside the query volume.
#include <xmmintrin.h>
#include "physlib_matrix_compare.h"
#include "sphere_box_contact.h" // Float sign and magnitude masks.
#include "physlib_tree_visibility.h"
#include "physlib_query_transform.h"
#include "physlib_tree_commands.h"
#include "port_differences.h"

enum
{
	k_physlib_tree_root_shift = 0x10,
	k_physlib_planes_per_group = 4
};

// The box of the whole tree spans 2^24 grid units along each axis.
#define k_physlib_tree_root_span 16777216.0f

// This view of s_visibility_sphere_query in visible_geometry_parts.cpp reads its point and radius as one vector to
// match the original's code. The #define gives the view the record's real name, so the code below writes
// s_visibility_sphere_query. The other views in this file work the same way.
#define s_visibility_sphere_vector_view s_visibility_sphere_query
struct s_visibility_sphere_vector_view
{
	__m128 center;
};
#undef s_visibility_sphere_vector_view

// The origin is in the geometry's coordinates. Its fourth component gives the number of grid units per unit of length.
// The tree's commands start at offset 0x30.
struct s_physlib_tree_header
{
	__m128 origin;
	char tree_header_after_origin[0x20]; // Includes the byte size at offset 0x20 used by visible_geometry_frustums.cpp.
	char root[1];
};

// The state of a walk at the root of the tree. Each branch has a base leaf index (offset), a grid corner
// and the values that commands of the tree store for it. At the root, the walk shifts each
// coordinate byte left by 16 bits to place it on the fixed-point grid.
// This view of s_physlib_tree_walk_state in physlib_bounds_tree_volume_queries.cpp starts at the root.
#define s_physlib_tree_root_state_view s_physlib_tree_walk_state
struct s_physlib_tree_root_state_view
{
	long offset;
	long command_value;
	PORT_ONLY(long other_command_values[PHYSLIB_TREE_VALUE_SLOTS - 1];)
	long corner_x;
	long corner_y;
	long corner_z;
	long shift;

	s_physlib_tree_root_state_view()
	{
		corner_x = 0;
		corner_y = 0;
		corner_z = 0;
		shift = k_physlib_tree_root_shift;
		offset = 0;
		command_value = 0;
	}
};
#undef s_physlib_tree_root_state_view

struct s_physlib_sphere_walk_center
{
	float x;
	float y;
	float z;
};

// This view of c_physlib_tree_sphere_collector in physlib_bounds_tree_volume_queries.cpp splits the sphere
// test into separate fields. Two extra fields, root_lower and root_upper, hold the root box.
// The walk takes its address from &walk.root_lower and narrows the box in place.
#define c_physlib_tree_sphere_setup_view c_physlib_tree_sphere_collector
class c_physlib_tree_sphere_setup_view
{
public:
	s_visibility_query_list *leaf_indices;
	char space_after_leaf_indices[0xc];
	float scale;
	char space_after_scale[0xc];
	s_visibility_query_list *enclosed_ranges;
	char space_after_ranges[0xc];
	s_physlib_sphere_walk_center doubled_center;
	float diameter;
	__m128 root_lower;
	__m128 root_upper;

	void physlib_tree_collect_touching_sphere(s_physlib_tree_walk_state *position, void const *root, __m128 const *root_box);
};
#undef c_physlib_tree_sphere_setup_view

// Packs one coefficient from each of four planes into a vector.
static inline void physlib_tree_pack_plane_terms(__m128 &vector, float lane0, float lane1, float lane2, float lane3)
{
	vector.m128_f32[0] = lane0;
	vector.m128_f32[1] = lane1;
	vector.m128_f32[2] = lane2;
	vector.m128_f32[3] = lane3;
}

// Each vector holds one coefficient from four planes. Each lane represents the same plane throughout.
struct s_physlib_plane_quad
{
	__m128 x;
	__m128 y;
	__m128 z;
	__m128 d;

	void set(plane3f const *plane0, plane3f const *plane1, plane3f const *plane2, plane3f const *plane3)
	{
		physlib_tree_pack_plane_terms(x, plane0->i, plane1->i, plane2->i, plane3->i);
		physlib_tree_pack_plane_terms(y, plane0->j, plane1->j, plane2->j, plane3->j);
		physlib_tree_pack_plane_terms(z, plane0->k, plane1->k, plane2->k, plane3->k);
		physlib_tree_pack_plane_terms(d, plane0->d, plane1->d, plane2->d, plane3->d);
	}
};

// Clearing the sign bit gives each normal component its absolute value.
static __declspec(align(16)) const unsigned long normal_magnitude_mask[4] =
{
	k_physlib_float_magnitude_mask, k_physlib_float_magnitude_mask,
	k_physlib_float_magnitude_mask, k_physlib_float_magnitude_mask
};

// This view of c_physlib_tree_plane_query in physlib_bounds_tree_volume_queries.cpp has the parts of
// its test as fields of its own.
#define c_physlib_tree_plane_setup_view c_physlib_tree_plane_query
class c_physlib_tree_plane_setup_view
{
public:
	s_visibility_query_list *leaf_indices;
	char space_after_leaf_indices[0xc];
	float scale;
	char space_after_scale[0xc];
	s_visibility_query_list *enclosed_ranges;
	char space_after_ranges[0xc];
	long group_count;
	char space_after_group_count[0xc];
	s_physlib_plane_quad groups[k_physlib_maximum_plane_groups];
	s_physlib_plane_quad magnitudes[k_physlib_maximum_plane_groups];

	// Prepares the plane coefficients for the box test. The group pointer starts just past the last
	// filled group. The test uses twice the box center, so it needs twice each plane's signed distance
	// at the tree origin. It uses the absolute normal components to project the box extents onto each normal.
	__forceinline void finish_groups(s_physlib_plane_quad *&group, s_physlib_tree_header const *tree)
	{
		s_physlib_plane_quad *last_magnitude = &magnitudes[group_count - 1];
		s_physlib_plane_quad *&magnitude = last_magnitude; // Both names follow the same cursor back through the groups.
		--group;
		for (; group >= groups; --group, --magnitude)
		{
			magnitude->x = _mm_and_ps(group->x, *(__m128 const *)normal_magnitude_mask);
			magnitude->y = _mm_and_ps(group->y, *(__m128 const *)normal_magnitude_mask);
			magnitude->z = _mm_and_ps(group->z, *(__m128 const *)normal_magnitude_mask);
			magnitude->d = _mm_setzero_ps();
			// The shuffles with k_physlib_splat_x, k_physlib_splat_y and k_physlib_splat_z repeat that coordinate of
			// the origin for all four planes.
			__m128 const origin = tree->origin;
			_mm_store_ps(group->d.m128_f32, _mm_add_ps(group->d, _mm_add_ps(_mm_add_ps(
				_mm_mul_ps(group->x, _mm_shuffle_ps(origin, origin, k_physlib_splat_x)),
				_mm_mul_ps(group->y, _mm_shuffle_ps(origin, origin, k_physlib_splat_y))),
				_mm_mul_ps(group->z, _mm_shuffle_ps(origin, origin, k_physlib_splat_z)))));
			__m128 const &distance = group->d;
			group->d = _mm_add_ps(distance, group->d);
		}
	}
	void physlib_tree_collect_within_planes(s_physlib_tree_walk_state *position, void const *root, s_physlib_bounds const *root_box);
};
#undef c_physlib_tree_plane_setup_view

// Collects the leaves that a volume bounded by planes may touch. The walk tests node boxes against up to
// 32 planes, four at a time. A view frustum supplies six.
// @retail 0x2dd930
void __cdecl physlib_tree_collect_in_planes(void *tree_data, s_visibility_plane_query const *query,
	s_visibility_query_list *leaf_indices, s_visibility_query_list *enclosed_ranges)
{
	s_physlib_tree_header const *tree = (s_physlib_tree_header const *)tree_data;
	c_physlib_tree_plane_query walk;
	walk.scale = 1.0f / tree->origin.m128_f32[3];
	void const *root = tree->root;
	walk.leaf_indices = leaf_indices;
	s_physlib_tree_walk_state root_state;
	s_physlib_bounds root_box;
	root_box.lower = _mm_setzero_ps();
	long const count = query->count;
	s_physlib_plane_quad *group = walk.groups;
	walk.group_count = 0;
	// The root box covers the whole grid. Its corners are relative to the tree's origin, in the geometry's units.
	root_box.upper = _mm_set_ps1(walk.scale * k_physlib_tree_root_span);
	long planes_packed = 0;
	plane3f const *plane = query->planes;
	// Each complete group fills four lanes. The remaining planes form one partial group.
	for (; planes_packed < (count & ~(k_physlib_planes_per_group - 1)); planes_packed += k_physlib_planes_per_group)
	{
		group->set(plane, plane + 1, plane + 2, plane + 3);
		group++;
		plane += k_physlib_planes_per_group;
		walk.group_count++;
	}
	plane3f const *second_plane = plane + 1;
	plane3f const *third_plane = plane + 2;
	// The cases fall through to fill unused lanes with the first plane of the last group.
	switch (count - planes_packed)
	{
	case 1:
		second_plane = plane;
	case 2:
		third_plane = plane;
	case 3:
		group->set(plane, second_plane, third_plane, plane);
		group++;
		walk.group_count++;
	}
	walk.finish_groups(group, tree);
	walk.enclosed_ranges = enclosed_ranges;
	walk.physlib_tree_collect_within_planes(&root_state, root, &root_box);
}

// Collects the leaves that a sphere may touch. The box test adds opposite corners to get twice the box
// center. To use the same scale, the walk takes the sphere's doubled center relative to the tree origin
// and its diameter.
// @retail 0x2ddbd0
void __cdecl physlib_tree_collect_in_sphere(void *visibility_tree, s_visibility_sphere_query const *query,
	s_visibility_query_list *leaf_indices, s_visibility_query_list *enclosed_ranges)
{
	s_physlib_tree_header const *tree = (s_physlib_tree_header const *)visibility_tree;
	c_physlib_tree_sphere_collector walk;
	walk.scale = 1.0f / tree->origin.m128_f32[3];
	walk.root_lower = _mm_setzero_ps();
	walk.leaf_indices = leaf_indices;
	char const *const &root = tree->root; // The address of the tree's first command.
	walk.root_upper = _mm_set_ps1(walk.scale * k_physlib_tree_root_span);
	s_physlib_tree_walk_state root_state;
	__m128 const relative = _mm_sub_ps(query->center, tree->origin);
	__m128 doubled = _mm_add_ps(relative, relative);
	walk.doubled_center.x = doubled.m128_f32[0];
	walk.doubled_center.y = doubled.m128_f32[1];
	walk.doubled_center.z = doubled.m128_f32[2];
	walk.diameter = query->center.m128_f32[3] + query->center.m128_f32[3];
	walk.enclosed_ranges = enclosed_ranges;
	walk.physlib_tree_collect_touching_sphere(&root_state, root, &walk.root_lower);
}
