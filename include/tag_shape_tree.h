/* A physics model keeps a tree in its tag to find the child shapes a ray or volume can touch. */

#ifndef TAG_SHAPE_TREE_H
#define TAG_SHAPE_TREE_H

#include "convex_shape_queries.h"
#include "impacts.h"
#include "havok_bsp_shape_owner.h"
#include "layout_checks.h"

struct s_havok_bounds_transform;
struct s_havok_local_bounds;
struct s_surface_key_array;
struct c_query_transform;
struct s_query_bounds;

/* Loading resolves the tag's child key to a list and sets the tree code. Rebuilding a tree
   that already has its pointers leaves both in place. */
struct c_shape_tree_members : c_model_shape
{
	union
	{
		s_physics_model_shape_key child_key;
		void *child;
	};
	byte *code;

	c_shape_tree_members() {}
	c_shape_tree_members(void *list, void *data) : child(list), code((byte *)data) {}
};

/* The tag owns the tree and its children. The list supplies the bounds for the whole model shape. */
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
	virtual long shape_kind() const { return k_havok_level_tree_kind; }

	virtual void get_bounds(s_havok_bounds_transform const &transform, float tolerance,
		s_havok_local_bounds &bounds) const;
	/* Projects the bounds along the given direction. */
	virtual float reach(__m128 const &direction) const;

	/* The cast keeps the closest hit. The collector reports hits to the callback as it finds them. */
	virtual s_havok_tree_cast_answer cast_ray(void const *ray, void *output);
	virtual void collect_hits(s_havok_shape_ray const *ray, s_havok_ray_body *body, c_query_callback *callback);

	/* Append the keys of candidate children for a sphere, oriented box or axis-aligned box. */
	virtual void query_sphere(__m128 const *sphere, s_surface_key_array *keys);
	virtual void query_box(c_query_transform const *matrix, __m128 const *extent, float tolerance,
		s_surface_key_array *keys);
	virtual void query_bounds(s_query_bounds const *bounds, s_surface_key_array *keys);
};

CHECK_OFFSET(c_physics_model_shape_tree, child, 0xc);
CHECK_OFFSET(c_physics_model_shape_tree, code, 0x10);
CHECK_SIZE(c_physics_model_shape_tree, 0x14);

#endif
