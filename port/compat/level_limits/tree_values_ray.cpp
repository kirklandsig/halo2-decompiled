// The search tree of a level's surfaces: a stream of commands that comes with the level. Some of them set one of four
// values, and a walk down the tree has to have room for all. This walk follows a ray, as a shot does.

#include "../../../src/havok_surface_tree_raycast.cpp"
#include "tree_values.h"

/* A surface that the ray misses. */
class c_test_leaf : public c_havok_raycast_leaf
{
public:
	virtual s_havok_ray_test_result cast_closest(s_havok_filtered_ray const *, s_havok_closest_ray_hit *)
	{
		s_havok_ray_test_result result;
		result.value = false;
		return result;
	}
	virtual void cast_reporting(s_havok_filtered_ray const *, void const *, c_query_callback *) {}
};
class c_test_surfaces : public c_havok_raycast_collection
{
public:
	c_test_leaf leaf;
	virtual c_havok_raycast_leaf *leaf_at_key(long key, void *)
	{
		if (leaf_count < (long)NUMBEROF(leaves))
			leaves[leaf_count++] = key;
		return &leaf;
	}
};

c_havok_tree_ray_cast::c_havok_tree_ray_cast() {}

/* From one corner of the tree to the other. */
static void walk_along_ray(void)
{
	static c_havok_tree_ray_cast cast;
	static c_test_surfaces surfaces;
	static s_havok_filtered_ray ray;
	static s_havok_closest_ray_hit closest;

	ray.from = _mm_set_ps1(0.0f);
	ray.to = _mm_set_ps1(16777215.0f);
	cast.havok_tree_cast_ray(&surfaces, tree, &ray, &closest);
}

static void port_test(void)
{
	check_walk(walk_along_ray, ROOM_OF(s_havok_ray_walk_state));
}
