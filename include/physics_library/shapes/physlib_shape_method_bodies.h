/* These macros define the PC version's virtual methods for shapes made at run time.
   Each shape shares its layout with a shape in the game's stored asset definitions (tags).
   Its queries call the corresponding tag class's methods through as_tag_shape, which returns the shape as
   that class. Each call names the class, because a virtual call would come back to the same query without end.
   physlib_virtual_methods.h declares the sphere, capsule and transform shape methods.
   A shape's source file uses the one macro for its kind: DEFINE_PHYSLIB_SPHERE_METHODS,
   DEFINE_PHYSLIB_CAPSULE_METHODS, DEFINE_PHYSLIB_TEMPORARY_CAPSULE_METHODS or
   DEFINE_PHYSLIB_TRANSFORM_SHAPE_METHODS. The other DEFINE macros hold the parts that these share.
   physlib_triangle_creation.cpp uses PHYSLIB_TRIANGLE_METHODS inside its class. */

#ifndef PHYSLIB_SHAPE_METHOD_BODIES_H
#define PHYSLIB_SHAPE_METHOD_BODIES_H

#if GAME_BUILD

#include "child_transform.h"
#include "physlib_object_base.h"
#include "physlib_sphere_cast.h"
#include "layout_checks.h"
#include "physics_part_tables.h"
#include "triangle_shape.h"

/* Defines the shape's name and type descriptor methods and its add_referenced_object method.
   These shapes ignore requests to add a referenced object. */
#define DEFINE_PHYSLIB_OBJECT_METHODS(own_class, tag_class) \
	unsigned int own_class::copy_name(char *buffer, unsigned int size) \
	{ \
		return as_tag_shape(this)->tag_class::copy_name(buffer, size); \
	} \
	void own_class::set_name(char const *name) { as_tag_shape(this)->tag_class::set_name(name); } \
	void *own_class::get_type_descriptor() { return as_tag_shape(this)->tag_class::get_type_descriptor(); } \
	void own_class::add_referenced_object(dword object) { as_tag_shape(this)->tag_class::add_referenced_object(object); }

/* Defines the destructor. It takes the shape's name, if it has one, out of the name registry. */
#define DEFINE_PHYSLIB_SHAPE_DESTRUCTOR(own_class, tag_class) \
	own_class::~own_class() \
	{ \
		if (size_and_flags & k_physlib_object_has_name_flag) \
		{ \
			size_and_flags &= k_physlib_object_size_mask; \
			as_tag_shape(this)->tag_class::set_name(0); \
		} \
	}

/* Defines the queries that a sphere and a capsule have in common. Each kind adds its own query for its vertices:
   get_vertices for the sphere and get_vertex_storage for the capsule. */
#define DEFINE_PHYSLIB_SHAPE_QUERIES(own_class, tag_class) \
	long own_class::shape_kind() const { return as_tag_shape(this)->tag_class::shape_kind(); } \
	void own_class::get_bounds(s_physlib_shape_transform const &transform, float tolerance, s_physlib_shape_bounds &out) const \
	{ \
		as_tag_shape(this)->tag_class::get_bounds(transform, tolerance, out); \
	} \
	float own_class::reach(__m128 const *direction) const { return as_tag_shape(this)->tag_class::reach(direction); } \
	s_physlib_sphere_cast_answer own_class::cast_ray(s_physlib_segment const *segment, s_physlib_sphere_ray_hit *hit) const \
	{ \
		return as_tag_shape(this)->tag_class::cast_ray(segment, hit); \
	} \
	void own_class::collect_hit(void const *query, s_physlib_hit_body_view const *body, \
		c_physlib_ray_hit_collector *collector) const \
	{ \
		as_tag_shape(this)->tag_class::collect_hit(query, body, collector); \
	} \
	s_physlib_shape_vertex_layout own_class::get_descriptor() const \
	{ \
		return as_tag_shape(this)->tag_class::get_descriptor(); \
	} \
	void own_class::get_support(__m128 const *direction, __m128 *out) const \
	{ \
		as_tag_shape(this)->tag_class::get_support(direction, out); \
	} \
	void own_class::gather(unsigned short const *offsets, int count, __m128 *out) const \
	{ \
		as_tag_shape(this)->tag_class::gather(offsets, count, out); \
	} \
	void own_class::get_first_vertex(__m128 *out) const { as_tag_shape(this)->tag_class::get_first_vertex(out); } \
	long own_class::vertex_limit() const { return as_tag_shape(this)->tag_class::vertex_limit(); }

/* Defines as_tag_shape, which returns the shape as its tag class. Both classes must have the same size. */
#define DEFINE_AS_TAG_SHAPE(own_class, tag_class) \
	CHECK_SIZE(own_class, sizeof(tag_class)); \
	static inline tag_class *as_tag_shape(own_class const *shape) { return (tag_class *)(void *)shape; }

/* Defines the virtual methods of a heap sphere using c_physics_sphere_shape. */
#define DEFINE_PHYSLIB_SPHERE_METHODS(own_class) \
	CHECK_LAYOUT(offsetof(own_class, radius) == offsetof(c_physics_sphere_shape, radius)); \
	DEFINE_AS_TAG_SHAPE(own_class, c_physics_sphere_shape) \
	DEFINE_PHYSLIB_SHAPE_DESTRUCTOR(own_class, c_physics_sphere_shape) \
	DEFINE_PHYSLIB_OBJECT_METHODS(own_class, c_physics_sphere_shape) \
	DEFINE_PHYSLIB_SHAPE_QUERIES(own_class, c_physics_sphere_shape) \
	__m128 *own_class::get_vertices(__m128 *out) const { return as_tag_shape(this)->c_physics_sphere_shape::get_vertices(out); }

/* Defines the queries of both kinds of capsules through c_physics_capsule_shape.
   first and second name the endpoint fields. */
#define DEFINE_PHYSLIB_CAPSULE_QUERIES(own_class, first, second) \
	CHECK_LAYOUT(offsetof(own_class, radius) == offsetof(c_physics_capsule_shape, radius)); \
	CHECK_LAYOUT(offsetof(own_class, first) == offsetof(c_physics_capsule_shape, endpoint_a)); \
	CHECK_LAYOUT(offsetof(own_class, second) == offsetof(c_physics_capsule_shape, endpoint_b)); \
	DEFINE_AS_TAG_SHAPE(own_class, c_physics_capsule_shape) \
	DEFINE_PHYSLIB_SHAPE_QUERIES(own_class, c_physics_capsule_shape) \
	long *own_class::get_vertex_storage(long unused_index) \
	{ \
		return as_tag_shape(this)->c_physics_capsule_shape::get_vertex_storage(unused_index); \
	}

/* Defines the virtual methods of a capsule on the heap. */
#define DEFINE_PHYSLIB_CAPSULE_METHODS(own_class, first, second) \
	DEFINE_PHYSLIB_CAPSULE_QUERIES(own_class, first, second) \
	DEFINE_PHYSLIB_SHAPE_DESTRUCTOR(own_class, c_physics_capsule_shape) \
	DEFINE_PHYSLIB_OBJECT_METHODS(own_class, c_physics_capsule_shape)

/* Defines the queries and the type descriptor of the temporary capsule. Its base handles the name and the cleanup. */
#define DEFINE_PHYSLIB_TEMPORARY_CAPSULE_METHODS(own_class, first, second) \
	DEFINE_PHYSLIB_CAPSULE_QUERIES(own_class, first, second) \
	void *own_class::get_type_descriptor() { return as_tag_shape(this)->c_physics_capsule_shape::get_type_descriptor(); }

/* Define the transform shape's methods using c_physics_transform_shape.
   The destructor calls the destructor of c_child_transform to release the child. */
#define DEFINE_PHYSLIB_TRANSFORM_SHAPE_METHODS(own_class) \
	CHECK_LAYOUT(offsetof(own_class, child) == offsetof(c_physics_transform_shape, child) && \
		offsetof(own_class, transform) == offsetof(c_physics_transform_shape, transform)); \
	static inline c_physics_transform_shape *as_tag_shape(own_class const *shape) \
	{ \
		return (c_physics_transform_shape *)(void *)shape; \
	} \
	own_class::~own_class() { ((c_child_transform *)this)->c_child_transform::~c_child_transform(); } \
	DEFINE_PHYSLIB_OBJECT_METHODS(own_class, c_physics_transform_shape) \
	long own_class::shape_kind() const { return as_tag_shape(this)->c_physics_transform_shape::shape_kind(); } \
	void own_class::get_bounds(s_extent_transform const *matrix, float tolerance, __m128 *bounds) \
	{ \
		as_tag_shape(this)->c_physics_transform_shape::get_bounds(matrix, tolerance, bounds); \
	} \
	float own_class::reach(__m128 const &direction) const \
	{ \
		return as_tag_shape(this)->c_physics_transform_shape::reach(direction); \
	} \
	c_physlib_child_ray_result own_class::cast_ray(s_physlib_child_ray const *ray, s_physlib_child_ray_hit *hit) const \
	{ \
		return as_tag_shape(this)->c_physics_transform_shape::cast_ray(ray, hit); \
	} \
	void own_class::collect_hit(s_physlib_child_ray const *ray, s_physlib_child_collidable const *body, void *collector) const \
	{ \
		as_tag_shape(this)->c_physics_transform_shape::collect_hit(ray, body, collector); \
	}

/* Define the methods inside the triangle class declared in physlib_triangle_creation.cpp.
   The queries use c_triangle_shape and its base, with the argument and result types those classes expect. */
#define PHYSLIB_TRIANGLE_METHODS(own_class) \
	virtual ~own_class() \
	{ \
		if (size_and_flags & k_physlib_object_has_name_flag) \
		{ \
			size_and_flags &= k_physlib_object_size_mask; \
			as_tag_shape()->c_triangle_shape::set_name(0); \
		} \
	} \
	virtual unsigned int copy_name(char *buffer, unsigned int size) { return as_tag_shape()->c_triangle_shape::copy_name(buffer, size); } \
	virtual void set_name(char const *name) { as_tag_shape()->c_triangle_shape::set_name(name); } \
	virtual void *get_type_descriptor() { return as_tag_shape()->c_triangle_shape::get_type_descriptor(); } \
	virtual void add_referenced_object(dword object) { as_tag_shape()->c_triangle_shape::add_referenced_object(object); } \
	virtual long shape_kind() const { return as_tag_shape()->c_triangle_shape::shape_kind(); } \
	virtual void get_bounds(void const *transform, float tolerance, s_physlib_convex_shape_bounds *out) const \
	{ \
		as_tag_shape()->c_triangle_shape::get_bounds(transform, tolerance, out); \
	} \
	virtual float reach(__m128 const *direction) const { return as_tag_shape()->c_triangle_shape::reach(direction); } \
	virtual s_physlib_convex_ray_result cast_ray(s_physlib_convex_ray_input const *input, s_physlib_convex_ray_output *output) const \
	{ \
		return as_tag_shape()->c_triangle_shape::cast_ray(input, output); \
	} \
	virtual void collect_hit(void const *query, s_physlib_hit_body_view const *body, c_physlib_ray_hit_collector *collector) const \
	{ \
		as_tag_shape()->c_triangle_shape::collect_hit(query, body, collector); \
	} \
	virtual s_physlib_shape_vertex_layout get_descriptor() const { return as_tag_shape()->c_triangle_shape::get_descriptor(); } \
	virtual __m128 *get_vertices(__m128 *out) const { return as_tag_shape()->c_triangle_shape::get_vertices(out); } \
	virtual void get_support(__m128 const *direction, __m128 *out) const \
	{ \
		as_tag_shape()->c_triangle_shape::get_support(direction, out); \
	} \
	virtual void gather(unsigned short const *offsets, int count, __m128 *out) const \
	{ \
		as_tag_shape()->c_triangle_shape::gather(offsets, count, out); \
	} \
	virtual void get_first_vertex(__m128 *out) const { as_tag_shape()->c_triangle_shape::get_first_vertex(out); } \
	virtual long vertex_limit() const { return as_tag_shape()->c_triangle_shape::vertex_limit(); } \
	c_triangle_shape *as_tag_shape() const \
	{ \
		CHECK_LAYOUT(offsetof(own_class, radius) == offsetof(c_triangle_shape, radius) && \
			offsetof(own_class, corners) == offsetof(c_triangle_shape, corners) && \
			sizeof(own_class) == sizeof(c_triangle_shape)); \
		return (c_triangle_shape *)(void *)this; \
	}

#else

/* The matching build leaves these methods out. physlib_virtual_methods.h says why. */
#define DEFINE_PHYSLIB_SPHERE_METHODS(own_class)
#define DEFINE_PHYSLIB_CAPSULE_METHODS(own_class, first, second)
#define DEFINE_PHYSLIB_TEMPORARY_CAPSULE_METHODS(own_class, first, second)
#define DEFINE_PHYSLIB_TRANSFORM_SHAPE_METHODS(own_class)
#define PHYSLIB_TRIANGLE_METHODS(own_class)

#endif

#endif
