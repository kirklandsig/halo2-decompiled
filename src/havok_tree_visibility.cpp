// @flags /O2 /GL-
// Havok (third-party physics library): collecting what a set of planes and
// what a sphere touch by walking a tree in fixed-point coordinates.
#include <xmmintrin.h>

struct s_visibility_query_list;

// a sphere: its centre, and its radius as the fourth term
struct s_visibility_sphere_query
{
	__m128 centre;
};

// the tree's origin, with the size of one unit as the fourth term, and the
// tree itself at 0x30
struct s_havok_tree_header
{
	__m128 origin;
	char unknown10[0x20];
	char root[1];
};

// the nodes still to visit
struct s_havok_tree_walk_state
{
	long node_offset;
	long command_value;
	long corner_x;
	long corner_y;
	long corner_z;
	long coordinate_shift;

	s_havok_tree_walk_state()
	{
		corner_x = 0;
		corner_y = 0;
		corner_z = 0;
		coordinate_shift = 0x10;
		node_offset = 0;
		command_value = 0;
	}
};

struct s_havok_sphere_walk_center
{
	float x;
	float y;
	float z;
};

class c_havok_tree_sphere_collector
{
public:
	s_visibility_query_list *second;
	char unknown4[0xc];
	float scale;
	char unknown14[0xc];
	s_visibility_query_list *first;
	char unknown24[0xc];
	s_havok_sphere_walk_center centre;
	float diameter;
	__m128 offset;
	__m128 fixed_scale;

	void havok_tree_collect_touching_sphere(s_havok_tree_walk_state *pending, void const *root, __m128 const *offset);
};

// a plane: its normal and its distance
struct s_havok_visibility_plane
{
	float x;
	float y;
	float z;
	float d;
};

// the planes to test against
struct s_visibility_plane_query
{
	long count;
	s_havok_visibility_plane const *planes;
};

// a vector's four lanes
static inline void havok_tree_pack_plane_terms(__m128 &vector, float a, float b, float c, float e)
{
	vector.m128_f32[0] = a;
	vector.m128_f32[1] = b;
	vector.m128_f32[2] = c;
	vector.m128_f32[3] = e;
}

// four planes, one term to a vector
struct s_havok_plane_quad
{
	__m128 x;
	__m128 y;
	__m128 z;
	__m128 d;

	// the four planes' terms, one plane to a lane
	void set(s_havok_visibility_plane const *a, s_havok_visibility_plane const *b, s_havok_visibility_plane const *c, s_havok_visibility_plane const *e)
	{
		havok_tree_pack_plane_terms(x, a->x, b->x, c->x, e->x);
		havok_tree_pack_plane_terms(y, a->y, b->y, c->y, e->y);
		havok_tree_pack_plane_terms(z, a->z, b->z, c->z, e->z);
		havok_tree_pack_plane_terms(d, a->d, b->d, c->d, e->d);
	}
};

static __declspec(align(16)) const unsigned long normal_magnitude_mask[4] = {0x7fffffff, 0x7fffffff, 0x7fffffff, 0x7fffffff};

// the tree's fixed-point coordinates: an offset, then a scale
struct s_havok_tree_node_box
{
	__m128 offset;
	__m128 scale;
};

// the walk that tests the tree's nodes against up to 32 planes, four at a
// time (havok_tree_collect_within_planes)
class c_havok_tree_plane_query
{
public:
	s_visibility_query_list *second;
	char unknown4[0xc];
	float scale;
	char unknown14[0xc];
	s_visibility_query_list *first;
	char unknown24[0xc];
	long group_count;
	char unknown34[0xc];
	s_havok_plane_quad groups[8];
	// the normals' terms' magnitudes
	s_havok_plane_quad magnitudes[8];

	// the groups before the first free one moved to the tree's origin with their
	// distances doubled, and their normals' magnitudes kept alongside
	__forceinline void finish_groups(s_havok_plane_quad *&group, s_havok_tree_header const *tree)
	{
		s_havok_plane_quad *last_magnitude = &magnitudes[group_count - 1];
		s_havok_plane_quad *&magnitude = last_magnitude;
		--group;
		for (; group >= groups; --group, --magnitude)
		{
			magnitude->x = _mm_and_ps(group->x, *(__m128 const *)normal_magnitude_mask);
			magnitude->y = _mm_and_ps(group->y, *(__m128 const *)normal_magnitude_mask);
			magnitude->z = _mm_and_ps(group->z, *(__m128 const *)normal_magnitude_mask);
			magnitude->d = _mm_setzero_ps();
			__m128 const origin = tree->origin;
			_mm_store_ps(group->d.m128_f32, _mm_add_ps(group->d, _mm_add_ps(_mm_add_ps(
				_mm_mul_ps(group->x, _mm_shuffle_ps(origin, origin, 0x00)),
				_mm_mul_ps(group->y, _mm_shuffle_ps(origin, origin, 0x55))),
				_mm_mul_ps(group->z, _mm_shuffle_ps(origin, origin, 0xaa)))));
			__m128 const &distance = group->d;
			group->d = _mm_add_ps(distance, group->d);
		}
	}
	void havok_tree_collect_within_planes(s_havok_tree_walk_state *pending, void const *root, s_havok_tree_node_box const *fixed_point);
};

// collects what the planes touch: the planes moved into the tree's
// coordinates four at a time (the last group padded with the first of its
// planes), with their normals' magnitudes alongside
// @retail 0x2dd930
void __cdecl havok_tree_collect_in_planes(void *data, s_visibility_plane_query const *query,
	s_visibility_query_list *second, s_visibility_query_list *first)
{
	s_havok_tree_header const *tree = (s_havok_tree_header const *)data;
	c_havok_tree_plane_query walk;
	walk.scale = 1.0f / tree->origin.m128_f32[3];
	void const *root = tree->root;
	walk.second = second;
	s_havok_tree_walk_state pending;
	s_havok_tree_node_box fixed_point;
	fixed_point.offset = _mm_setzero_ps();
	long const count = query->count;
	s_havok_plane_quad *group = walk.groups;
	walk.group_count = 0;
	fixed_point.scale = _mm_set_ps1(walk.scale * 16777216.0f);
	long quads_done = 0;
	s_havok_visibility_plane const *plane = query->planes;
	for (; quads_done < (count & ~3); quads_done += 4)
	{
		group->set(plane, plane + 1, plane + 2, plane + 3);
		group++;
		plane += 4;
		walk.group_count++;
	}
	s_havok_visibility_plane const *second_plane = plane + 1;
	s_havok_visibility_plane const *third_plane = plane + 2;
	switch (count - quads_done)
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
	walk.first = first;
	walk.havok_tree_collect_within_planes(&pending, root, &fixed_point);
}

// Collects the nodes of a collision tree that a sphere touches or holds.
// @retail 0x2ddbd0
void __cdecl havok_tree_collect_in_sphere(void *data, s_visibility_sphere_query const *query,
	s_visibility_query_list *second, s_visibility_query_list *first)
{
	s_havok_tree_header const *tree = (s_havok_tree_header const *)data;
	c_havok_tree_sphere_collector walk;
	walk.scale = 1.0f / tree->origin.m128_f32[3];
	walk.offset = _mm_setzero_ps();
	walk.second = second;
	char const *const &root = tree->root;
	walk.fixed_scale = _mm_set_ps1(walk.scale * 16777216.0f);
	s_havok_tree_walk_state pending;
	__m128 const relative = _mm_sub_ps(query->centre, tree->origin);
	__m128 doubled = _mm_add_ps(relative, relative);
	walk.centre.x = doubled.m128_f32[0];
	walk.centre.y = doubled.m128_f32[1];
	walk.centre.z = doubled.m128_f32[2];
	walk.diameter = query->centre.m128_f32[3] + query->centre.m128_f32[3];
	walk.first = first;
	walk.havok_tree_collect_touching_sphere(&pending, root, &walk.offset);
}
