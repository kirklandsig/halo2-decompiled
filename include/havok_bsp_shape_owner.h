// The shape of the whole level: the collection of its surfaces, instances and scenery (c_shape_global_owner),
// joined with the search tree from the tag of the structure BSP.
#ifndef HAVOK_BSP_SHAPE_OWNER_H
#define HAVOK_BSP_SHAPE_OWNER_H
#include "havok_tree_shape.h"
#include "havok_reference.h"
#include <xmmintrin.h>
#include <stddef.h>
struct s_havok_bounds_transform;
struct s_havok_local_bounds;
struct s_surface_key_array;
struct c_query_transform;
struct s_query_bounds;
struct s_havok_tree_shape_type;
extern s_havok_tree_shape_type g_havok_tree_shape_type;

// The searches leave out surfaces that are not there at the moment and look into the instances of the level's
// geometry. object is the collection once more, with a reference of its own.
struct c_shape_owner : c_shape_library_base_a
{
	c_havok_reference_counted *object;
	c_shape_owner(c_havok_reference_counted *collection, long tree_code);
	virtual ~c_shape_owner();
	virtual unsigned int v1(char *buffer, unsigned int size);
	virtual void v2(char const *name);
	virtual void *v3() { return &g_havok_tree_shape_type; }
	virtual void v4(void *) {}
	virtual long v5() { return 0x13; }
	virtual float reach(__m128 const &direction) const;
	virtual s_havok_tree_cast_answer cast_ray(void const *ray, void *output);
	virtual void collect_hits(s_havok_shape_ray const *ray, s_havok_ray_context *output, c_collision_instance_query *callback);
	virtual void query_sphere(const __m128 *sphere, s_surface_key_array *keys);
	virtual void query_box(const c_query_transform *matrix, const __m128 *extent, real tolerance, s_surface_key_array *keys);
	virtual void query_bounds(const s_query_bounds *bounds, s_surface_key_array *keys);
};

typedef char assert_shape_owner_child[offsetof(c_shape_owner, user_data) + 4 == 0xc ? 1 : -1];
typedef char assert_shape_owner_reference[offsetof(c_shape_owner, object) == 0x14 ? 1 : -1];

/* Joins the collection with the search tree at +0x1e4 of the structure BSP's tag, and keeps the new shape
   in g_havok_bsp_shape_owner too. */
c_shape_owner *__fastcall havok_bsp_create_shape_owner(c_havok_reference_counted *collection);

#endif
