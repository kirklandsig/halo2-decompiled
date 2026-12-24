// @flags /O2 /GL-
// A ray cast uses the tree to find candidate keys, then tests the corresponding child shapes.
// Each call builds a fresh cast on the stack.
#include <xmmintrin.h>

struct s_havok_shape_ray;
struct s_havok_ray_context;
class c_collision_instance_query;

// The cast returns the hit flag by value in a separate object to match the original's code.
struct s_havok_tree_cast_answer
{
	s_havok_tree_cast_answer() {}

	bool hit;
};

// The constructor clears the leaf filter. The cast then copies the filter from the incoming ray.
struct c_havok_tree_ray_cast
{
	__m128 unknown0[4];
	long field_40;
	long field_44;
	char unknown48[0x50 - 0x48];
	__m128 unknown50[2];

	c_havok_tree_ray_cast();
	s_havok_tree_cast_answer havok_tree_cast_ray(void const *shape, void const *tree, void const *ray, void *output);
	void havok_tree_collect_ray_hits(void const *shape, void const *tree, s_havok_shape_ray const *ray, s_havok_ray_context *output, c_collision_instance_query *callback);
};

// The child collection at offset 0xc resolves keys from the tree at offset 0x10.
struct c_shape_library_base_a
{
	char unknown0[0xc];
	void const *shape;
	void const *tree;

	s_havok_tree_cast_answer havok_tree_shape_cast_ray(void const *ray, void *output);
	void havok_tree_shape_collect_hits(s_havok_shape_ray const *ray, s_havok_ray_context *output, c_collision_instance_query *callback);
};

// The return value tells whether the ray hit a child. The output holds the closest hit and its key.
// @retail 0x2df6e0
s_havok_tree_cast_answer c_shape_library_base_a::havok_tree_shape_cast_ray(void const *ray, void *output)
{
	c_havok_tree_ray_cast cast;
	return cast.havok_tree_cast_ray(shape, tree, ray, output);
}

// The callback receives hits as the cast visits leaves and can shorten the remaining search.
// @retail 0x2df720
void c_shape_library_base_a::havok_tree_shape_collect_hits(s_havok_shape_ray const *ray, s_havok_ray_context *output, c_collision_instance_query *callback)
{
	c_havok_tree_ray_cast cast;
	cast.havok_tree_collect_ray_hits(shape, tree, ray, output, callback);
}
