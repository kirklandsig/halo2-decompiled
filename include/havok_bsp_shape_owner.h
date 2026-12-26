/* The level's physics shape joins the structure BSP search tree to the collection of surfaces,
   instances and scenery. */

#ifndef HAVOK_BSP_SHAPE_OWNER_H
#define HAVOK_BSP_SHAPE_OWNER_H

#include "havok_tree_shape.h"
#include "havok_reference.h"
#include <xmmintrin.h>
#include "layout_checks.h"

enum { k_havok_level_tree_kind = 0x13 };

struct s_surface_key_array;
struct c_query_transform;
struct s_query_bounds;
struct s_havok_tree_shape_type;

extern s_havok_tree_shape_type g_havok_tree_shape_type;

/* The level tree holds an extra reference to the collection. Its volume queries discard inactive
   keys and expand instances with at most 8192 surfaces into individual surface keys. */
struct c_havok_level_tree_shape : c_havok_tree_shape
{
	c_havok_reference_counted *level_collection;
	c_havok_level_tree_shape(c_havok_reference_counted *collection, long tree_code);
	virtual ~c_havok_level_tree_shape();

	/* Returns the full name length even if truncated, or zero if unnamed. A null name removes it. */
	virtual unsigned int copy_name(char *buffer, unsigned int size);
	virtual void set_name(char const *name);
	virtual void *get_type_descriptor() { return &g_havok_tree_shape_type; }
	virtual void add_referenced_object(void *) {}
	virtual long shape_kind() { return k_havok_level_tree_kind; }

	/* Largest projection of a corner of the local bounds onto direction. */
	virtual float reach(__m128 const &direction) const;

	/* Returns whether a child was hit and writes the closest hit and its key. */
	virtual s_havok_tree_cast_answer cast_ray(void const *ray, void *output);

	/* The callback receives hits as the search visits leaves and can shorten the ray. */
	virtual void collect_hits(s_havok_shape_ray const *ray, s_havok_ray_body *body, c_query_callback *callback);

	/* The fourth component of the center gives the sphere radius. */
	virtual void query_sphere(const __m128 *sphere, s_surface_key_array *keys);

	/* Search a transformed box given by its half extents and a distance tolerance. */
	virtual void query_box(
		const c_query_transform *matrix, const __m128 *extent, real tolerance, s_surface_key_array *keys);

	/* Search an axis-aligned world box. Instance searches use a tolerance of 0.0001. */
	virtual void query_bounds(const s_query_bounds *bounds, s_surface_key_array *keys);
};

CHECK_LAYOUT(offsetof(c_havok_level_tree_shape, user_data) + 4 == 0xc);
CHECK_OFFSET(c_havok_level_tree_shape, level_collection, 0x14);

/* Returns the new tree shape and stores it in g_havok_bsp_shape_owner until destruction. */
c_havok_level_tree_shape *__fastcall havok_bsp_create_shape_owner(c_havok_reference_counted *collection);

#endif
