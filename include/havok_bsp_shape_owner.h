// The shape of the whole level: the collection of its surfaces, instances and scenery (c_havok_level_surface_collection),
// joined with the search tree from the tag of the structure BSP.
#ifndef HAVOK_BSP_SHAPE_OWNER_H
#define HAVOK_BSP_SHAPE_OWNER_H
#include "havok_tree_shape.h"
#include "havok_reference.h"
#include <xmmintrin.h>
#include "layout_checks.h"
struct s_havok_bounds_transform;
struct s_havok_local_bounds;
struct s_surface_key_array;
struct c_query_transform;
struct s_query_bounds;
struct s_havok_tree_shape_type;
extern s_havok_tree_shape_type g_havok_tree_shape_type;

// The searches leave out surfaces that are not there at the moment and look into the instances of the level's
// geometry. level_collection is the collection once more, with a reference of its own.
struct c_havok_level_tree_shape : c_havok_tree_shape
{
	c_havok_reference_counted *level_collection;
	c_havok_level_tree_shape(c_havok_reference_counted *collection, long tree_code);
	virtual ~c_havok_level_tree_shape();
	virtual unsigned int copy_name(char *buffer, unsigned int size);
	virtual void set_name(char const *name);
	virtual void *get_type_descriptor() { return &g_havok_tree_shape_type; }
	virtual void add_referenced_object(void *) {}
	virtual long shape_kind() { return 0x13; }
	virtual float reach(__m128 const &direction) const;
	virtual s_havok_tree_cast_answer cast_ray(void const *ray, void *output);
	virtual void collect_hits(s_havok_shape_ray const *ray, s_havok_ray_body *body, c_query_callback *callback);
	virtual void query_sphere(const __m128 *sphere, s_surface_key_array *keys);
	virtual void query_box(const c_query_transform *matrix, const __m128 *extent, real tolerance, s_surface_key_array *keys);
	virtual void query_bounds(const s_query_bounds *bounds, s_surface_key_array *keys);
};

CHECK_LAYOUT(offsetof(c_havok_level_tree_shape, user_data) + 4 == 0xc);
CHECK_OFFSET(c_havok_level_tree_shape, level_collection, 0x14);

/* Joins the collection with the search tree at +0x1e4 of the structure BSP's tag, and keeps the new shape
   in g_havok_bsp_shape_owner too. */
c_havok_level_tree_shape *__fastcall havok_bsp_create_shape_owner(c_havok_reference_counted *collection);

#endif
