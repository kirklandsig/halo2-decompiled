// @flags /O2 /GL-
// Havok (third-party physics library): casting a ray against a shape library:
// the cast is an object built on the stack (0x2df670 clears it), run over the
// shape and the tree the library keeps at +0xc and +0x10.
#include <xmmintrin.h>

struct s_havok_shape_ray;
struct s_havok_ray_context;
class c_collision_instance_query;

// whether a cast hit, given back by value
struct s_havok_tree_cast_answer
{
	s_havok_tree_cast_answer() {}

	bool hit;
};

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

struct c_shape_library_base_a
{
	char unknown0[0xc];
	void const *shape;
	void const *tree;

	s_havok_tree_cast_answer havok_tree_shape_cast_ray(void const *ray, void *output);
	void havok_tree_shape_collect_hits(s_havok_shape_ray const *ray, s_havok_ray_context *output, c_collision_instance_query *callback);
};

// Casts a ray against a tree shape and tells whether it hit.
// @retail 0x2df6e0
s_havok_tree_cast_answer c_shape_library_base_a::havok_tree_shape_cast_ray(void const *ray, void *output)
{
	c_havok_tree_ray_cast cast;
	return cast.havok_tree_cast_ray(shape, tree, ray, output);
}

// Casts a ray against a tree shape and passes the hits to a callback.
// @retail 0x2df720
void c_shape_library_base_a::havok_tree_shape_collect_hits(s_havok_shape_ray const *ray, s_havok_ray_context *output, c_collision_instance_query *callback)
{
	c_havok_tree_ray_cast cast;
	cast.havok_tree_collect_ray_hits(shape, tree, ray, output, callback);
}
