/* The level's physics shape joins the search tree of the structure BSP (the loaded section of the level) to the
   collection of surfaces, instances and scenery. physlib_bsp_create_level_tree_shape builds it. The name of this file
   and the global g_physlib_bsp_shape_owner (physlib_bsp_surface_shapes.h) call this tree shape the shape owner. */

#ifndef PHYSLIB_BSP_SHAPE_OWNER_H
#define PHYSLIB_BSP_SHAPE_OWNER_H

#include "physlib_tree_shape.h"
#include "physlib_reference.h"
#include <xmmintrin.h>
#include "layout_checks.h"

struct s_surface_key_array;
struct c_query_transform;
struct s_query_bounds;
struct s_physlib_tree_shape_type;

extern s_physlib_tree_shape_type g_physlib_tree_shape_type;

/* The level tree holds a second reference to the collection. Its volume queries append candidate
   keys, then remove the inactive keys from the whole list. A key names one child of the collection.
   physlib_bsp_surface_keys.h explains its bits and when it is active. Instances with at most 8192 surfaces
   are replaced by individual surface keys at the end of the list. */
struct c_physlib_level_tree_shape : c_physlib_tree_shape
{
	c_physlib_reference_counted *level_collection;
	c_physlib_level_tree_shape(c_physlib_reference_counted *collection, long tree_code);
	virtual ~c_physlib_level_tree_shape();

	/* Returns the full name length. A name of size bytes or more leaves no terminator.
	   An unnamed shape returns zero and leaves the buffer untouched. */
	virtual unsigned int copy_name(char *buffer, unsigned int size);

	/* Registers a name for the shape. A null name removes the registered name. */
	virtual void set_name(char const *name);
	virtual void *get_type_descriptor() { return &g_physlib_tree_shape_type; }
	/* Ignores the supplied object. The pointer overload has its own virtual slot.
	   The inherited dword slot stays in place. */
	virtual void add_referenced_object(void *) {}
	virtual long shape_kind() { return _physlib_shape_type_mopp; }

	/* Returns the largest dot product of direction with a corner of the local bounds.
	   The direction need not have unit length. */
	virtual float reach(__m128 const &direction) const;

	/* Returns true if the ray hits a child closer than the initial hit fraction.
	   The caller supplies that fraction in output. The closest hit and its key go there. */
	virtual s_physlib_tree_cast_answer cast_ray(void const *ray, void *output);

	/* Tests the ray against the tree's children and reports hits to the callback as
	   the search visits leaves. The callback can shorten the remaining search. */
	virtual void collect_hits(s_physlib_shape_ray const *ray, s_physlib_ray_body *body, c_query_callback *callback);

	/* Adds keys for level shapes the sphere may touch to the caller's list. Filtering
	   and instance expansion also apply to keys already there. The first three components
	   of sphere give the center and the fourth gives the radius. */
	virtual void query_sphere(const __m128 *sphere, s_surface_key_array *keys);

	/* Appends candidate keys for a transformed box given by its half extents and a distance tolerance.
	   Filtering and instance expansion also apply to keys already in the list. */
	virtual void query_box(
		const c_query_transform *matrix, const __m128 *extent, real tolerance, s_surface_key_array *keys);

	/* Appends candidate keys for an axis-aligned box in world coordinates.
	   Filtering and instance expansion also apply to keys already in the list.
	   Instance searches use a tolerance of 0.0001. */
	virtual void query_bounds(const s_query_bounds *bounds, s_surface_key_array *keys);
};

CHECK_LAYOUT(offsetof(c_physlib_level_tree_shape, user_data) + k_physlib_tree_user_bytes == 0xc);
CHECK_OFFSET(c_physlib_level_tree_shape, level_collection, 0x14);

/* Builds the level's tree shape over the collection and returns it. g_physlib_bsp_shape_owner points to the shape
   until its destruction, without taking another reference. */
c_physlib_level_tree_shape *__fastcall physlib_bsp_create_level_tree_shape(c_physlib_reference_counted *collection);

#endif
