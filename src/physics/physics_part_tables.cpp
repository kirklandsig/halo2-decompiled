// @flags /O2 /Gr
/* Biped and creature tags store collision shapes in three blocks. When the map loads,
   s_tag_shape_table::construct_shapes makes the shapes usable where they lie, by installing their virtual functions.
   Most of those virtual functions follow get_shape. Each passes its call on to the class that holds the
   physics library's code for a sphere, a capsule or a transform. Both classes describe the same object,
   and the layout checks compare their fields. Other capsule functions are in physlib_capsule_bounds.cpp,
   physlib_capsule_ends.cpp and physlib_capsule_vertex_layout.cpp. physlib_bsp_surface_shapes.cpp also defines
   functions for both the capsule and the transform. */

#include "physlib_transform_type_get_description.h"
#include "base_definitions.h"
#include "physics_part_tables.h"
#include "convex_shape_queries.h"
#include "physlib_sphere_cast.h"
#include <new>
#include "layout_checks.h"
#include "object_tag_definitions.h"
#include "physlib_tag_shape_queries.h"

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

CHECK_OFFSET(s_tag_shape_table, dead_sphere_count, offsetof(s_biped_movement, dead_sphere_shapes));
CHECK_OFFSET(s_tag_shape_table, capsule_count, offsetof(s_biped_movement, pill_shapes));
CHECK_OFFSET(s_tag_shape_table, sphere_count, offsetof(s_biped_movement, sphere_shapes));

// Constructs the shapes of all three blocks where they lie in the tag. This installs their virtual functions and
// links each transform to its sphere, and leaves the geometry stored in the tag as it is.
// map_construct_physics_shapes calls it.
// @retail 0x1c2390
void s_tag_shape_table::construct_shapes()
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

// Returns the shape with this index for the contact test: a capsule if the tag has any, otherwise the transform
// that places a sphere. It never selects a dead sphere, the shape of a fallen character.
// @retail 0x1c2460
c_tag_shape *s_tag_shape_table::get_shape(long index)
{
	if (capsule_count)
	{
		return &capsules[index].capsule;
	}
	return &spheres[index].placement;
}

/* The sphere and its base classes. All three shapes share the functions of c_named_tag_shape.
   The sphere and capsule also share those of c_radius_tag_shape.
   get_support and gather pass the direction and index addresses as longs. The library reads neither,
   since a sphere has a single vertex at its origin. */
CHECK_LAYOUT(offsetof(c_physics_sphere_shape, radius) == offsetof(c_physlib_sphere_cast_view, radius));
CHECK_SIZE(c_physics_sphere_shape, sizeof(c_physlib_sphere_cast_view));

unsigned int c_named_tag_shape::copy_name(char *buffer, unsigned int size)
{
	return ((c_physlib_object_base *)this)->c_physlib_object_base::copy_name(buffer, size);
}

void c_named_tag_shape::set_name(char const *name)
{
	((c_physlib_object_base *)this)->c_physlib_object_base::set_name(name);
}

void *c_physics_sphere_shape::get_type_descriptor()
{
	return ((c_physlib_sphere_type_source *)this)->physlib_sphere_get_type();
}

void c_named_tag_shape::add_referenced_object(dword value)
{
	((c_physlib_object_base *)this)->c_physlib_object_base::add_referenced_object(value);
}

void c_physics_sphere_shape::get_bounds(s_physlib_shape_transform const &transform, float tolerance,
	s_physlib_shape_bounds &out) const
{
	((c_physlib_centered_sphere const *)this)->get_bounds((s_physlib_sphere_placement const *)&transform, tolerance, (__m128 *)&out);
}

float c_radius_tag_shape::reach(__m128 const *direction) const
{
	return ((c_convex_shape const *)this)->c_convex_shape::reach(direction);
}

s_physlib_sphere_cast_answer c_physics_sphere_shape::cast_ray(s_physlib_segment const *segment,
	s_physlib_sphere_ray_hit *hit) const
{
	return ((c_physlib_sphere_cast_view const *)this)->physlib_sphere_cast_segment(segment, hit);
}

void c_radius_tag_shape::collect_hit(void const *query, s_physlib_hit_body_view const *body, c_physlib_ray_hit_collector *collector) const
{
	((c_convex_shape const *)this)->c_convex_shape::collect_hit(query, body, collector);
}

s_physlib_shape_vertex_layout c_physics_sphere_shape::get_descriptor() const
{
	return ((c_physlib_centered_sphere const *)this)->get_descriptor();
}

__m128 *c_physics_sphere_shape::get_vertices(__m128 *out) const
{
	return ((c_physlib_sphere_vertex_source const *)this)->physlib_sphere_get_vertices(out);
}

void c_physics_sphere_shape::get_support(__m128 const *direction, __m128 *out) const
{
	((c_physlib_centered_sphere const *)this)->physlib_sphere_get_support_vertex((long)direction, out);
}

void c_physics_sphere_shape::gather(unsigned short const *indices, int count, __m128 *out) const
{
	((c_physlib_centered_sphere const *)this)->physlib_sphere_gather_vertices((long)indices, count, out);
}

void c_physics_sphere_shape::get_first_vertex(__m128 *out) const
{
	((c_physlib_centered_sphere const *)this)->physlib_sphere_get_first_vertex(out);
}

/* The capsule. */
CHECK_LAYOUT(offsetof(c_physics_capsule_shape, endpoint_a) == offsetof(c_physlib_capsule_cast_view, vertices));
CHECK_OFFSET(c_physics_capsule_shape, endpoint_b, 0x20);
CHECK_SIZE(c_physics_capsule_shape, sizeof(c_physlib_capsule_cast_view));

void *c_physics_capsule_shape::get_type_descriptor()
{
	return ((c_physlib_capsule_type_source *)this)->physlib_capsule_get_type();
}

s_physlib_sphere_cast_answer c_physics_capsule_shape::cast_ray(s_physlib_segment const *segment,
	s_physlib_sphere_ray_hit *hit) const
{
	return ((c_physlib_capsule_cast_view *)this)->physlib_capsule_cast_segment(segment, hit);
}

long *c_physics_capsule_shape::get_vertex_storage(long index)
{
	return ((c_shape_first_vector *)this)->get_vertex_storage(index);
}

void c_physics_capsule_shape::gather(unsigned short const *offsets, int count, __m128 *out) const
{
	((c_convex_shape const *)this)->c_convex_shape::gather(offsets, count, out);
}

/* The transform that places a sphere. */
CHECK_LAYOUT(offsetof(c_physlib_transform_shape_view, child) == offsetof(c_physics_transform_shape, child));
CHECK_LAYOUT(offsetof(c_physlib_transform_shape_view, rotation_x) == offsetof(c_physics_transform_shape, transform));

void *c_physics_transform_shape::get_type_descriptor()
{
	return ((c_physlib_transform_type_source *)this)->physlib_transform_shape_get_type();
}

long c_physics_transform_shape::shape_kind() const
{
	return ((c_physlib_transform_shape_kind *)this)->physlib_transform_shape_get_kind();
}

// Computes the bounds of the placed shape under a further transform, expanded by the tolerance. The library takes
// the tolerance as the bits of a long and the bounds by address. The union preserves the float's bit pattern.
void c_physics_transform_shape::get_bounds(s_extent_transform const *transform, float tolerance, __m128 *bounds)
{
	union
	{
		float value;
		long bits;
	} tolerance_bits;
	tolerance_bits.value = tolerance;
	((c_physlib_transform_shape_view *)this)->physlib_transform_shape_get_bounds(transform, tolerance_bits.bits, (long)bounds);
}
