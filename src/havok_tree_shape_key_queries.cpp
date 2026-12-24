// @flags /O2 /GL-
// Havok (third-party physics library): a library of surfaces queried for the
// keys of the surfaces a sphere, a box or a pair of bounds touches; each query
// is an object built on the stack whose constructor or method does the work, over the
// tree the library keeps at +0x10.
#include <xmmintrin.h>

struct s_surface_key_array
{
	unsigned long *keys;
	long count;
};

struct c_query_transform
{
	__m128 axes[3];
	__m128 position;
};

struct s_query_bounds
{
	__m128 minimum, maximum;
};

class c_havok_tree_sphere_query
{
public:
	__m128 storage[2];

	void havok_tree_query_sphere(void const *tree, const __m128 *sphere, s_surface_key_array *keys);
};

class c_havok_tree_box_query
{
public:
	__m128 storage[4];

	void havok_tree_query_transformed_box(void const *tree, const c_query_transform *matrix, const __m128 *extent, float tolerance, s_surface_key_array *keys);
};

class c_havok_tree_bounds_query
{
public:
	__m128 storage[4];

	void havok_tree_query_bounds(void const *tree, const s_query_bounds *bounds, s_surface_key_array *keys);
};

struct c_surface_query_library
{
	char unknown0[0x10];
	void const *tree;

	void query_sphere(const __m128 *sphere, s_surface_key_array *keys);
	void query_box(const c_query_transform *matrix, const __m128 *extent, float tolerance, s_surface_key_array *keys);
	void query_bounds(const s_query_bounds *bounds, s_surface_key_array *keys);
};

// @retail 0x2df5e0
void c_surface_query_library::query_sphere(const __m128 *sphere, s_surface_key_array *keys)
{
	c_havok_tree_sphere_query query;
	query.havok_tree_query_sphere(tree, sphere, keys);
}

// @retail 0x2df610
void c_surface_query_library::query_box(const c_query_transform *matrix, const __m128 *extent, float tolerance, s_surface_key_array *keys)
{
	c_havok_tree_box_query query;
	query.havok_tree_query_transformed_box(tree, matrix, extent, tolerance, keys);
}

// @retail 0x2df640
void c_surface_query_library::query_bounds(const s_query_bounds *bounds, s_surface_key_array *keys)
{
	c_havok_tree_bounds_query query;
	query.havok_tree_query_bounds(tree, bounds, keys);
}
