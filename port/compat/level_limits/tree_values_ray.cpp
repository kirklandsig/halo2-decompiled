// Tests that a ray, such as a shot, reaches the same surfaces when the level's
// search tree sets any of the four values that the walk carries down a branch.
// The walk never uses them.

#include "../../../src/physics_library/shapes/physlib_surface_tree_raycast.cpp"
#include "tree_values.h"

/* A surface that the ray misses. */
class c_test_leaf : public c_physlib_raycast_leaf
{
public:
	virtual s_physlib_ray_test_result cast_ray(s_physlib_filtered_ray const *, s_physlib_single_ray_hit *)
	{
		s_physlib_ray_test_result result;
		result.value = false;
		return result;
	}
	virtual void collect_hit(s_physlib_filtered_ray const *, void const *, c_query_callback *) {}
};
class c_test_surfaces : public c_physlib_raycast_collection
{
public:
	c_test_leaf leaf;
	virtual c_physlib_raycast_leaf *leaf_at_key(long key, void *)
	{
		record_leaf(key);
		return &leaf;
	}
};

c_physlib_tree_ray_cast::c_physlib_tree_ray_cast() {}

/* Casts a ray between opposite corners of the tree and records the surface keys it visits.
   Each surface reports a miss so the ray can continue to the other end. */
static void walk_along_ray(void)
{
	static c_physlib_tree_ray_cast cast;
	static c_test_surfaces surfaces;
	static s_physlib_filtered_ray ray;
	static s_physlib_single_ray_hit hit;

	ray.from = _mm_set_ps1(0.0f);
	ray.to = _mm_set_ps1(MAX_TREE_COORDINATE);
	cast.physlib_tree_cast_ray(&surfaces, tree, &ray, &hit);
}

static void port_test(void)
{
	check_walk(walk_along_ray, ROOM_OF(s_physlib_ray_walk_state));
}
