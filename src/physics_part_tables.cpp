// @flags /O2 /Gr
/* Biped and creature tags store collision shapes in three blocks. The game installs
   the library's shape operations in place when the map loads. */

#include "base_definitions.h"
#include "physics_part_tables.h"
#include "convex_shape_queries.h"
#include "havok_sphere_cast.h"
#include <new>
#include "layout_checks.h"
#include "object_tag_definitions.h"

/* The destructors never run, because the shapes lie in tag data. */

// @retail 0x1c2370 deleting
c_physics_sphere_shape::~c_physics_sphere_shape()
{
	__assume(0);
}

// @retail 0x1c2380 deleting
c_physics_transform_shape::~c_physics_transform_shape()
{
	__assume(0);
}

// @retail 0x1c2360 deleting
c_physics_capsule_shape::~c_physics_capsule_shape()
{
	__assume(0);
}

// The biped tag calls the first block dead_sphere_shapes. Each sphere element
// holds the sphere and its placement. A capsule element holds just the capsule.
struct s_part_table
{
	byte unknown00[0x20];
	long dead_sphere_count;
	s_physics_transformed_sphere *dead_spheres;
	long capsule_count;
	s_physics_capsule_element *capsules;
	long sphere_count;
	s_physics_transformed_sphere *spheres;

	void construct_shapes();
	c_part *get_shape(long index);
};

CHECK_OFFSET(s_part_table, dead_sphere_count, offsetof(s_biped_movement, dead_sphere_shapes));
CHECK_OFFSET(s_part_table, capsule_count, offsetof(s_biped_movement, pill_shapes));
CHECK_OFFSET(s_part_table, sphere_count, offsetof(s_biped_movement, sphere_shapes));

// map_construct_physics_shapes calls this to install the virtual functions in place and link each
// transform to its sphere without overwriting the geometry stored in the tag.
// @retail 0x1c2390
void s_part_table::construct_shapes()
{
	long i;

	for (i = 0; i < dead_sphere_count; i++)
	{
		s_physics_transformed_sphere *sphere_element = &dead_spheres[i];
		new (&sphere_element->sphere) c_physics_sphere_shape;
		new (&sphere_element->placement) c_physics_transform_shape(&sphere_element->sphere);
	}
	for (i = 0; i < capsule_count; i++)
	{
		new (&capsules[i].capsule) c_physics_capsule_shape;
	}
	for (i = 0; i < sphere_count; i++)
	{
		s_physics_transformed_sphere *sphere_element = &spheres[i];
		new (&sphere_element->sphere) c_physics_sphere_shape;
		new (&sphere_element->placement) c_physics_transform_shape(&sphere_element->sphere);
	}
}

// The contact test indexes the capsule block if it exists, otherwise the sphere block.
// It never selects a dead sphere.
// @retail 0x1c2460
c_part *s_part_table::get_shape(long index)
{
	if (capsule_count)
	{
		return &capsules[index].capsule;
	}
	return &spheres[index].placement;
}

// These views let the library query a sphere directly in the tag.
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
	long vtable;
	long size_flags_and_reference_count;
	long user_value;
	float radius;

	s_havok_sphere_vertex_layout get_descriptor() const;
	void havok_sphere_get_support_vertex(long direction_address, __m128 *out) const;
	void havok_sphere_gather_vertices(long indices_address, int count, __m128 *out) const;
	void havok_sphere_get_first_vertex(__m128 *out) const;
	void get_bounds(const s_havok_sphere_placement *transform, float tolerance, __m128 *out) const;
};

class c_havok_sphere_vertex_source
{
public:
	long vtable;
	long size_flags_and_reference_count;
	long user_value;
	float radius;

	__m128 *havok_sphere_get_vertices(__m128 *out) const;
};

CHECK_LAYOUT(offsetof(c_physics_sphere_shape, radius) == offsetof(c_havok_sphere_cast_view, radius));
CHECK_SIZE(c_physics_sphere_shape, sizeof(c_havok_sphere_cast_view));

unsigned int c_part_registry::copy_name(char *buffer, unsigned int size)
{
	return ((c_havok_object_base *)this)->c_havok_object_base::copy_name(buffer, size);
}

void c_part_registry::set_name(char const *name)
{
	((c_havok_object_base *)this)->c_havok_object_base::set_name(name);
}

void *c_physics_sphere_shape::get_type_descriptor()
{
	return ((c_havok_sphere_type_source *)this)->havok_sphere_get_type();
}

void c_part_registry::add_referenced_object(dword value)
{
	((c_havok_object_base *)this)->c_havok_object_base::add_referenced_object(value);
}

void c_physics_sphere_shape::get_bounds(s_havok_shape_transform const &transform, float tolerance,
	s_havok_shape_bounds &out) const
{
	((c_havok_centered_sphere const *)this)->get_bounds((s_havok_sphere_placement const *)&transform, tolerance, (__m128 *)&out);
}

float c_radius_part::reach(__m128 const *direction) const
{
	return ((c_convex_shape const *)this)->c_convex_shape::reach(direction);
}

s_havok_sphere_cast_answer c_physics_sphere_shape::cast_ray(s_havok_sphere_cast_segment const *segment,
	s_havok_sphere_ray_hit *hit) const
{
	return ((c_havok_sphere_cast_view const *)this)->havok_sphere_cast_segment(segment, hit);
}

void c_radius_part::collect_hit(void const *query, s_havok_hit_body_view const *body, c_havok_ray_hit_collector *collector) const
{
	((c_convex_shape const *)this)->c_convex_shape::collect_hit(query, body, collector);
}

s_havok_sphere_vertex_layout c_physics_sphere_shape::get_descriptor() const
{
	return ((c_havok_centered_sphere const *)this)->get_descriptor();
}

__m128 *c_physics_sphere_shape::get_vertices(__m128 *out) const
{
	return ((c_havok_sphere_vertex_source const *)this)->havok_sphere_get_vertices(out);
}

void c_physics_sphere_shape::get_support(__m128 const *direction, __m128 *out) const
{
	((c_havok_centered_sphere const *)this)->havok_sphere_get_support_vertex((long)direction, out);
}

void c_physics_sphere_shape::gather(unsigned short const *indices, int count, __m128 *out) const
{
	((c_havok_centered_sphere const *)this)->havok_sphere_gather_vertices((long)indices, count, out);
}

void c_physics_sphere_shape::get_first_vertex(__m128 *out) const
{
	((c_havok_centered_sphere const *)this)->havok_sphere_get_first_vertex(out);
}

// The tag capsule as the library's capsule functions see it.
struct s_havok_capsule_type;
struct c_havok_capsule_type_source
{
	s_havok_capsule_type *havok_capsule_get_type();
};

class c_havok_capsule_cast_view
{
public:
	char unknown00[sizeof(c_part)];
	float radius;
	__m128 vertices[k_physics_capsule_endpoint_count];

	s_havok_sphere_cast_answer havok_capsule_cast_segment(s_havok_sphere_cast_segment const *segment, s_havok_sphere_ray_hit *hit);
};

CHECK_LAYOUT(offsetof(c_physics_capsule_shape, endpoint_a) == offsetof(c_havok_capsule_cast_view, vertices));
CHECK_OFFSET(c_physics_capsule_shape, endpoint_b, 0x20);
CHECK_SIZE(c_physics_capsule_shape, sizeof(c_havok_capsule_cast_view));

void *c_physics_capsule_shape::get_type_descriptor()
{
	return ((c_havok_capsule_type_source *)this)->havok_capsule_get_type();
}

s_havok_sphere_cast_answer c_physics_capsule_shape::cast_ray(s_havok_sphere_cast_segment const *segment,
	s_havok_sphere_ray_hit *hit) const
{
	return ((c_havok_capsule_cast_view *)this)->havok_capsule_cast_segment(segment, hit);
}

long *c_physics_capsule_shape::get_vertex_storage(long index)
{
	return ((c_shape_first_vector *)this)->get_vertex_storage(index);
}

void c_physics_capsule_shape::gather(unsigned short const *offsets, int count, __m128 *out) const
{
	((c_convex_shape const *)this)->c_convex_shape::gather(offsets, count, out);
}

// The shape that places another one, as the library's transform shape functions see it.
struct s_havok_transform_shape_type;
struct c_havok_transform_type_source
{
	s_havok_transform_shape_type *havok_transform_shape_get_type();
};

struct c_havok_transform_shape_kind
{
	long havok_transform_shape_get_kind();
};

class c_havok_bounded_child;

class c_havok_transform_shape_view
{
public:
	char unknown00[sizeof(c_part)];
	c_havok_bounded_child *target;
	__m128 rotation_x;
	__m128 rotation_y;
	__m128 rotation_z;
	__m128 translation;

	void havok_transform_shape_get_bounds(s_extent_transform const *transform, long tolerance_bits, long bounds_address);
};

CHECK_LAYOUT(offsetof(c_havok_transform_shape_view, target) == offsetof(c_physics_transform_shape, owner));
CHECK_LAYOUT(offsetof(c_havok_transform_shape_view, rotation_x) == offsetof(c_physics_transform_shape, transform));

void *c_physics_transform_shape::get_type_descriptor()
{
	return ((c_havok_transform_type_source *)this)->havok_transform_shape_get_type();
}

long c_physics_transform_shape::shape_kind() const
{
	return ((c_havok_transform_shape_kind *)this)->havok_transform_shape_get_kind();
}

// The library takes the tolerance as the bits of a long. The union preserves the float's bit pattern.
void c_physics_transform_shape::get_bounds(s_extent_transform const *transform, float tolerance, __m128 *bounds)
{
	union
	{
		float value;
		long bits;
	} tolerance_bits;
	tolerance_bits.value = tolerance;
	((c_havok_transform_shape_view *)this)->havok_transform_shape_get_bounds(transform, tolerance_bits.bits, (long)bounds);
}
