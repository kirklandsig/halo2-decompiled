// The tree shape of a physics model tag: a list of child shapes and the tree that finds the children a query
// touches. physics_model_construct_shapes (src/physics_model_shapes.cpp) constructs it inside the tag.

#ifndef TAG_SHAPE_TREE_H
#define TAG_SHAPE_TREE_H

#include "convex_shape_queries.h"
#include "impacts.h"
#include "havok_tree_shape.h"

struct s_havok_bounds_transform;
struct s_havok_local_bounds;
struct s_surface_key_array;
struct c_query_transform;
struct s_query_bounds;

// In the tag as it is loaded, child_key names the list of children. The constructor with arguments replaces
// it with a pointer to the list and sets the tree's code. The one without arguments keeps both as they are.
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

struct c_physics_model_shape_tree : c_shape_tree_members
{
	c_physics_model_shape_tree() { reference_count = 0x80; }
	c_physics_model_shape_tree(void *list, void *data) : c_shape_tree_members(list, data) { reference_count = 0x80; }
	virtual ~c_physics_model_shape_tree();
	virtual void *v3();
	virtual long shape_kind() const { return 0x13; }
	virtual void get_bounds(s_havok_bounds_transform const &transform, float tolerance, s_havok_local_bounds &bounds) const;
	virtual float reach(__m128 const &direction) const;
	virtual s_havok_tree_cast_answer cast_ray(void const *ray, void *output);
	virtual void collect_hits(s_havok_shape_ray const *ray, s_havok_ray_context *output, c_collision_instance_query *callback);
	virtual void query_sphere(__m128 const *sphere, s_surface_key_array *keys);
	virtual void query_box(c_query_transform const *matrix, __m128 const *extent, float tolerance, s_surface_key_array *keys);
	virtual void query_bounds(s_query_bounds const *bounds, s_surface_key_array *keys);
};

typedef char assert_tag_tree_child[(offsetof(c_physics_model_shape_tree, child) == 0xc) ? 1 : -1];
typedef char assert_tag_tree_code[(offsetof(c_physics_model_shape_tree, code) == 0x10) ? 1 : -1];
typedef char assert_tag_tree_size[(sizeof(c_physics_model_shape_tree) == 0x14) ? 1 : -1];

#endif
