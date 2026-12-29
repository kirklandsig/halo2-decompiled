/* The tree that a physics model keeps in its tag to find the child shapes a ray or volume can touch without
   visiting all of them. level_collision_shape.cpp uses the same class for the surfaces of a collision BSP. */

#ifndef TAG_SHAPE_TREE_H
#define TAG_SHAPE_TREE_H

#include "convex_shape_queries.h"
#include "impacts.h"
#include "physlib_bsp_shape_owner.h"
#include "layout_checks.h"

struct s_physlib_bounds_transform;
struct s_physlib_bounds;
struct s_surface_key_array;
struct c_query_transform;
struct s_query_bounds;

/* What a tree needs: the collection of children and the code, the commands that a search follows down the tree.
   Loading resolves the tag's child key to a list and sets the code. Rebuilding a tree
   that already has its pointers leaves both in place. */
struct c_shape_tree_members : c_model_shape
{
	union
	{
		s_physics_model_element_key child_key;
		void *child;
	};
	byte *code;

	c_shape_tree_members() {}
	c_shape_tree_members(void *list, void *data) : child(list), code((byte *)data) {}
};

/* The tree as a shape that the physics library can test. The tag owns the tree and its children. A model's shape
   list or a collision BSP's surface collection supplies the bounds of the whole tree. */
struct c_physics_model_shape_tree : c_shape_tree_members
{
	enum { k_tag_shape_reference_count = 0x80 };

	c_physics_model_shape_tree() { reference_count = k_tag_shape_reference_count; }
	c_physics_model_shape_tree(void *list, void *data) : c_shape_tree_members(list, data)
	{
		reference_count = k_tag_shape_reference_count;
	}
	virtual ~c_physics_model_shape_tree();
	virtual void *get_type_descriptor();
	virtual long shape_kind() const { return _physlib_shape_type_mopp; }

	virtual void get_bounds(s_physlib_bounds_transform const &transform, float tolerance,
		s_physlib_bounds &bounds) const;

	/* Returns how far the tree reaches along a direction: the largest dot product of direction with a corner of
	   the local bounds. The direction need not have unit length. */
	virtual float reach(__m128 const &direction) const;

	/* Tests a ray against the children and tells whether it hits one. The caller sets the initial hit fraction
	   in output, which has the layout of s_physlib_collected_hit. The last hit reported and its child key remain
	   there. A child that ignores the current fraction can replace a nearer hit with a farther one. */
	virtual s_physlib_tree_cast_answer cast_ray(void const *ray, void *output);

	/* Tests a ray against the children and reports every hit to the callback as the search finds it.
	   The callback can shorten the remaining search. */
	virtual void collect_hits(s_physlib_shape_ray const *ray, s_physlib_ray_body *body, c_query_callback *callback);

	/* Append the keys of the children that a sphere, an oriented box or an axis-aligned box may touch.
	   A sphere holds its center in the first three components and its radius in the fourth. For the oriented
	   box, extent gives the half extents and tolerance expands the transformed bounds on each side. */
	virtual void query_sphere(__m128 const *sphere, s_surface_key_array *keys);
	virtual void query_box(c_query_transform const *matrix, __m128 const *extent, float tolerance,
		s_surface_key_array *keys);
	virtual void query_bounds(s_query_bounds const *bounds, s_surface_key_array *keys);
};

CHECK_OFFSET(c_physics_model_shape_tree, child, 0xc);
CHECK_OFFSET(c_physics_model_shape_tree, code, 0x10);
CHECK_SIZE(c_physics_model_shape_tree, 0x14);

#endif
