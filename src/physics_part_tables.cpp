// @flags /O2 /Gr
/* PHYSICS_PART_TABLES.CPP: the shape objects that biped ('bipd', at +0x264)
   and creature ('crea', at +0xd4) tags hold in place in three blocks
   (map_physics_shapes.cpp constructs them after the tags load). The objects
   have virtual functions, so they must be constructed where they lie;
   simulation_object_motion.cpp asks the first one for its shape type (7) and its
   radius at +0xc. */

#include "base_definitions.h"
#include "ai_clumps.h"
#include "globals.h"
#include "physics_part_tables.h"
#include "convex_shape_queries.h"
#include "havok_sphere_cast.h"
#include <new>

/* the destructors are never called: the objects live in tag data */
// @retail 0x1c2370 deleting
c_part_a::~c_part_a()
{
	__assume(0);
}

// @retail 0x1c2380 deleting
c_part_b::~c_part_b()
{
	__assume(0);
}

// @retail 0x1c2360 deleting
c_part_c::~c_part_c()
{
	__assume(0);
}

/* the three blocks, at +0x20 of the tag's physics data */
struct s_part_table
{
	byte unknown00[0x20];
	long pair_a_count;
	s_pair_element *pairs_a;
	long single_count;
	s_single_element *singles;
	long pair_b_count;
	s_pair_element *pairs_b;

	void construct_shapes();
	c_part *get_shape(long index);
};

/* constructs every shape of the three blocks in place */
// @retail 0x1c2390
void s_part_table::construct_shapes()
{
	long i;

	for (i = 0; i < pair_a_count; i++)
	{
		s_pair_element *pair = &pairs_a[i];
		new (&pair->a) c_part_a;
		new (&pair->b) c_part_b(&pair->a);
	}
	for (i = 0; i < single_count; i++)
	{
		new (&singles[i].c) c_part_c;
	}
	for (i = 0; i < pair_b_count; i++)
	{
		s_pair_element *pair = &pairs_b[i];
		new (&pair->a) c_part_a;
		new (&pair->b) c_part_b(&pair->a);
	}
}

/* the shape of the given element: from the second block when it has any,
   otherwise the second shape of the third block's pair */
// @retail 0x1c2460
c_part *s_part_table::get_shape(long index)
{
	if (single_count)
	{
		return &singles[index].c;
	}
	return &pairs_b[index].b;
}


// The radius-only tag shape uses the sphere operations at 0x4554c0.
struct s_havok_sphere_placement;
struct s_havok_sphere_type;
struct c_havok_sphere_type_source
{
    s_havok_sphere_type *havok_sphere_get_type();
};

struct s_havok_sphere_vertex_layout
{
	long kind;
	bool flag;
	long stride;

	s_havok_sphere_vertex_layout(long kind_, long stride_, bool flag_)
	{
		kind = kind_;
		stride = stride_;
		flag = flag_;
	}
};

class c_havok_centered_sphere
{
public:
	long field_0;
	long field_4;
	long field_8;
	float radius;

	s_havok_sphere_vertex_layout get_descriptor() const;
	void havok_sphere_get_support_vertex(long a, __m128 *out) const;
	void havok_sphere_gather_vertices(long a, int count, __m128 *out) const;
	void havok_sphere_get_first_vertex(__m128 *out) const;
	void get_bounds(const s_havok_sphere_placement *body, float tolerance, __m128 *out) const;
};

class c_havok_sphere_vertex_source
{
public:
	long field_0;
	long field_4;
	long field_8;
	float field_c;

	__m128 *havok_sphere_get_vertices(__m128 *out) const;
};

typedef char assert_tag_sphere_radius[(offsetof(c_part_a, radius) == offsetof(c_havok_sphere_cast_view, radius)) ? 1 : -1];
typedef char assert_tag_sphere_size[(sizeof(c_part_a) == sizeof(c_havok_sphere_cast_view)) ? 1 : -1];

unsigned int c_part_registry::v1(char *buffer, unsigned int size)
{
	return ((c_a *)this)->c_a::v1(buffer, size);
}

void c_part_registry::v2(char const *name)
{
	((c_a *)this)->c_a::v2(name);
}

void *c_part_a::v3()
{
	return ((c_havok_sphere_type_source *)this)->havok_sphere_get_type();
}

void c_part_registry::v4(dword value)
{
	((c_a *)this)->c_a::v4(value);
}

void c_part_a::get_bounds(s_havok_shape_transform const &transform, float tolerance, s_havok_shape_bounds &out) const
{
	((c_havok_centered_sphere const *)this)->get_bounds((s_havok_sphere_placement const *)&transform, tolerance, (__m128 *)&out);
}

float c_radius_part::reach(__m128 const *direction) const
{
	return ((c_convex_shape const *)this)->c_convex_shape::reach(direction);
}

s_havok_sphere_cast_answer c_part_a::cast_ray(s_havok_sphere_cast_segment const *segment, s_havok_sphere_ray_hit *hit) const
{
	return ((c_havok_sphere_cast_view const *)this)->havok_sphere_cast_segment(segment, hit);
}

void c_radius_part::collect_hit(void const *query, s_havok_hit_body_view const *body, c_havok_ray_hit_collector *collector) const
{
	((c_convex_shape const *)this)->c_convex_shape::collect_hit(query, body, collector);
}

s_havok_sphere_vertex_layout c_part_a::get_descriptor() const
{
	return ((c_havok_centered_sphere const *)this)->get_descriptor();
}

__m128 *c_part_a::get_vertices(__m128 *out) const
{
	return ((c_havok_sphere_vertex_source const *)this)->havok_sphere_get_vertices(out);
}

void c_part_a::get_support(__m128 const *direction, __m128 *out) const
{
	((c_havok_centered_sphere const *)this)->havok_sphere_get_support_vertex((long)direction, out);
}

void c_part_a::gather(unsigned short const *indices, int count, __m128 *out) const
{
	((c_havok_centered_sphere const *)this)->havok_sphere_gather_vertices((long)indices, count, out);
}

void c_part_a::get_first_vertex(__m128 *out) const
{
	((c_havok_centered_sphere const *)this)->havok_sphere_get_first_vertex(out);
}

struct s_havok_capsule_type;
struct c_havok_capsule_type_source
{
    s_havok_capsule_type *havok_capsule_get_type();
};

class c_havok_capsule_cast_view
{
public:
	char unknown0[0xc];
	float radius;
	__m128 vertices[2];

	s_havok_sphere_cast_answer havok_capsule_cast_segment(s_havok_sphere_cast_segment const *segment, s_havok_sphere_ray_hit *hit);
};

typedef char assert_segment_first_end[(offsetof(c_part_c, endpoint_a) == offsetof(c_havok_capsule_cast_view, vertices)) ? 1 : -1];
typedef char assert_segment_last_end[(offsetof(c_part_c, endpoint_b) == 0x20) ? 1 : -1];
typedef char assert_segment_size[(sizeof(c_part_c) == sizeof(c_havok_capsule_cast_view)) ? 1 : -1];

void *c_part_c::v3()
{
	return ((c_havok_capsule_type_source *)this)->havok_capsule_get_type();
}

s_havok_sphere_cast_answer c_part_c::cast_ray(s_havok_sphere_cast_segment const *segment, s_havok_sphere_ray_hit *hit) const
{
	return ((c_havok_capsule_cast_view *)this)->havok_capsule_cast_segment(segment, hit);
}

long *c_part_c::get_vertex_storage(long index)
{
	return ((c_shape_first_vector *)this)->get_vertex_storage(index);
}

void c_part_c::gather(unsigned short const *offsets, int count, __m128 *out) const
{
	((c_convex_shape const *)this)->c_convex_shape::gather(offsets, count, out);
}


struct s_havok_transform_shape_type;
struct c_havok_transform_type_source
{
	s_havok_transform_shape_type *havok_transform_shape_get_type();
};

struct c_havok_transform_shape_kind
{
	long havok_transform_shape_get_kind();
};

struct s_havok_transform_shape_values;
class c_havok_bounded_child;

class c_havok_transform_shape_view
{
public:
	char field_0[0xc];
	c_havok_bounded_child *target;
	__m128 rotation_x;
	__m128 field_20;
	__m128 field_30;
	__m128 field_40;

	void havok_transform_shape_get_description(s_havok_transform_shape_values *out) const;
	void havok_transform_shape_get_bounds(s_extent_transform const *transform, long arg_1, long arg_2);
};

typedef char assert_transform_query_child[
	(offsetof(c_havok_transform_shape_view, target) == offsetof(c_part_b, owner)) ? 1 : -1];
typedef char assert_transform_query_matrix[
	(offsetof(c_havok_transform_shape_view, rotation_x) == offsetof(c_part_b, transform)) ? 1 : -1];

void *c_part_b::v3()
{
	return ((c_havok_transform_type_source *)this)->havok_transform_shape_get_type();
}

long c_part_b::shape_kind() const
{
	return ((c_havok_transform_shape_kind *)this)->havok_transform_shape_get_kind();
}

void c_part_b::get_bounds(s_extent_transform const *transform, float tolerance, __m128 *bounds)
{
	union { float value; long bits; } distance;
	distance.value = tolerance;
	((c_havok_transform_shape_view *)this)->havok_transform_shape_get_bounds(transform, distance.bits, (long)bounds);
}
