// @flags /O2 /GL-
// These queries append candidate child keys from tree cells that overlap a sphere or box.
// In a level tree, a key can identify a whole geometry instance.
// Each query keeps its search state on the stack.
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

// Ray casts use the same tree pointer at offset 0x10.
struct c_surface_query_library
{
	char unknown0[0x10];
	void const *tree;

	void query_sphere(const __m128 *sphere, s_surface_key_array *keys);
	void query_box(const c_query_transform *matrix, const __m128 *extent, float tolerance, s_surface_key_array *keys);
	void query_bounds(const s_query_bounds *bounds, s_surface_key_array *keys);
};

// The first three components give the sphere's centre and the fourth gives its radius.
// @retail 0x2df5e0
void c_surface_query_library::query_sphere(const __m128 *sphere, s_surface_key_array *keys)
{
	c_havok_tree_sphere_query query;
	query.havok_tree_query_sphere(tree, sphere, keys);
}

// The search uses the transformed box's axis-aligned bounds, expanded on each side by the tolerance.
// @retail 0x2df610
void c_surface_query_library::query_box(const c_query_transform *matrix, const __m128 *half_extents, float tolerance, s_surface_key_array *keys)
{
	c_havok_tree_box_query query;
	query.havok_tree_query_transformed_box(tree, matrix, half_extents, tolerance, keys);
}

// The search converts the two corners directly to the tree's fixed-point grid.
// @retail 0x2df640
void c_surface_query_library::query_bounds(const s_query_bounds *bounds, s_surface_key_array *keys)
{
	c_havok_tree_bounds_query query;
	query.havok_tree_query_bounds(tree, bounds, keys);
}
