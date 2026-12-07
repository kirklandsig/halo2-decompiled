// @flags /O2 /Gr
/* PHYSICS_PART_TABLES.CPP: the shape objects that biped ('bipd', at +0x264)
   and creature ('crea', at +0xd4) tags hold in place in three blocks
   (unknown_11c840.cpp constructs them after the tags load). The objects
   have virtual functions, so they must be constructed where they lie;
   unknown_0a9ef0.cpp asks the first one for its shape type (7) and its
   radius at +0xc. */

#include "unknown_11c920.h"
#include "unknown_26b230.h"
#include "globals.h"
#include "physics_part_tables.h"
#include "convex_shape_queries.h"
#include "sphere_2deda0.h"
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
struct s_2decd0_body;
struct object_480348;
struct class_2df3f0
{
    object_480348 *function_2df3f0();
};

struct descriptor_2decd0
{
	long kind;
	bool flag;
	long stride;

	descriptor_2decd0(long kind_, long stride_, bool flag_)
	{
		kind = kind_;
		stride = stride_;
		flag = flag_;
	}
};

class class_2decd0
{
public:
	long field_0;
	long field_4;
	long field_8;
	float radius;

	descriptor_2decd0 get_descriptor() const;
	void function_2decf0(long a, __m128 *out) const;
	void function_2ded10(long a, int count, __m128 *out) const;
	void function_2ded40(__m128 *out) const;
	void get_bounds(const s_2decd0_body *body, float tolerance, __m128 *out) const;
};

class class_2defb0
{
public:
	long field_0;
	long field_4;
	long field_8;
	float field_c;

	__m128 *function_2defb0(__m128 *out) const;
};

typedef char assert_tag_sphere_radius[(offsetof(c_part_a, radius) == offsetof(sphere_2deda0, radius)) ? 1 : -1];
typedef char assert_tag_sphere_size[(sizeof(c_part_a) == sizeof(sphere_2deda0)) ? 1 : -1];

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
	return ((class_2df3f0 *)this)->function_2df3f0();
}

void c_part_registry::v4(dword value)
{
	((c_a *)this)->c_a::v4(value);
}

void c_part_a::get_bounds(transform_2de0f0 const &transform, float tolerance, bounds_2de0f0 &out) const
{
	((class_2decd0 const *)this)->get_bounds((s_2decd0_body const *)&transform, tolerance, (__m128 *)&out);
}

float c_radius_part::reach(__m128 const *direction) const
{
	return ((c_convex_shape const *)this)->c_convex_shape::reach(direction);
}

answer_2deda0 c_part_a::cast_ray(segment_2deda0 const *segment, hit_2deda0 *hit) const
{
	return ((sphere_2deda0 const *)this)->function_2deda0(segment, hit);
}

void c_radius_part::collect_hit(void const *query, body_2df110 const *body, collector_2df110 *collector) const
{
	((c_convex_shape const *)this)->c_convex_shape::collect_hit(query, body, collector);
}

descriptor_2decd0 c_part_a::get_descriptor() const
{
	return ((class_2decd0 const *)this)->get_descriptor();
}

__m128 *c_part_a::get_vertices(__m128 *out) const
{
	return ((class_2defb0 const *)this)->function_2defb0(out);
}

void c_part_a::get_support(__m128 const *direction, __m128 *out) const
{
	((class_2decd0 const *)this)->function_2decf0((long)direction, out);
}

void c_part_a::gather(unsigned short const *indices, int count, __m128 *out) const
{
	((class_2decd0 const *)this)->function_2ded10((long)indices, count, out);
}

void c_part_a::get_first_vertex(__m128 *out) const
{
	((class_2decd0 const *)this)->function_2ded40(out);
}

struct object_480320;
struct class_2df310
{
    object_480320 *function_2df310();
};

class capsule_2de1b0
{
public:
	char unknown0[0xc];
	float radius;
	__m128 vertices[2];

	answer_2deda0 function_2de1b0(segment_2deda0 const *segment, hit_2deda0 *hit);
};

typedef char assert_segment_first_end[(offsetof(c_part_c, field_10) == offsetof(capsule_2de1b0, vertices)) ? 1 : -1];
typedef char assert_segment_last_end[(offsetof(c_part_c, field_20) == 0x20) ? 1 : -1];
typedef char assert_segment_size[(sizeof(c_part_c) == sizeof(capsule_2de1b0)) ? 1 : -1];

void *c_part_c::v3()
{
	return ((class_2df310 *)this)->function_2df310();
}

answer_2deda0 c_part_c::cast_ray(segment_2deda0 const *segment, hit_2deda0 *hit) const
{
	return ((capsule_2de1b0 *)this)->function_2de1b0(segment, hit);
}

long *c_part_c::get_vertex_storage(long index)
{
	return ((c_shape_first_vector *)this)->get_vertex_storage(index);
}

void c_part_c::gather(unsigned short const *offsets, int count, __m128 *out) const
{
	((c_convex_shape const *)this)->c_convex_shape::gather(offsets, count, out);
}


struct object_480370;
struct class_2df4b0
{
	object_480370 *function_2df4b0();
};

struct class_2de7a0
{
	long function_2de7a0();
};

struct s_2de810;
class class_2de850_target;

class class_2de810
{
public:
	char field_0[0xc];
	class_2de850_target *target;
	__m128 field_10;
	__m128 field_20;
	__m128 field_30;
	__m128 field_40;

	void function_2de810(s_2de810 *out) const;
	void function_2de850(s_extent_transform const *transform, long arg_1, long arg_2);
};

typedef char assert_transform_query_child[
	(offsetof(class_2de810, target) == offsetof(c_part_b, owner)) ? 1 : -1];
typedef char assert_transform_query_matrix[
	(offsetof(class_2de810, field_10) == offsetof(c_part_b, transform)) ? 1 : -1];

void *c_part_b::v3()
{
	return ((class_2df4b0 *)this)->function_2df4b0();
}

long c_part_b::shape_kind() const
{
	return ((class_2de7a0 *)this)->function_2de7a0();
}

void c_part_b::get_bounds(s_extent_transform const *transform, float tolerance, __m128 *bounds)
{
	union { float value; long bits; } distance;
	distance.value = tolerance;
	((class_2de810 *)this)->function_2de850(transform, distance.bits, (long)bounds);
}
