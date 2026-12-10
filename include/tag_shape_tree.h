#ifndef TAG_SHAPE_TREE_H
#define TAG_SHAPE_TREE_H

#include "convex_shape_queries.h"
#include "impacts.h"
#include "unknown_1eb350.h"

struct transform_2df220;
struct bounds_2df220;
struct s_surface_key_array;
struct c_query_transform;
struct s_query_bounds;

// The tag builder resolves the child key and installs the tree's code.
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

struct c_1ea9b0 : c_shape_tree_members
{
	c_1ea9b0() { unknown06 = 0x80; }
	c_1ea9b0(void *list, void *data) : c_shape_tree_members(list, data) { unknown06 = 0x80; }
	virtual ~c_1ea9b0();
	virtual void *v3();
	virtual long shape_kind() const { return 0x13; }
	virtual void get_bounds(transform_2df220 const &transform, float tolerance, bounds_2df220 &bounds) const;
	virtual float reach(__m128 const &direction) const;
	virtual result_2df6e0 cast_ray(void const *ray, void *output);
	virtual void collect_hits(s_244980_ray const *ray, s_244980_output *output, c_244c10 *callback);
	virtual void query_sphere(__m128 const *sphere, s_surface_key_array *keys);
	virtual void query_box(c_query_transform const *matrix, __m128 const *extent, float tolerance, s_surface_key_array *keys);
	virtual void query_bounds(s_query_bounds const *bounds, s_surface_key_array *keys);
};

typedef char assert_tag_tree_child[(offsetof(c_1ea9b0, child) == 0xc) ? 1 : -1];
typedef char assert_tag_tree_code[(offsetof(c_1ea9b0, code) == 0x10) ? 1 : -1];
typedef char assert_tag_tree_size[(sizeof(c_1ea9b0) == 0x14) ? 1 : -1];

#endif
