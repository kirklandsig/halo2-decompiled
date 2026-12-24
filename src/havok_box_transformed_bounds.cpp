// @flags /O2 /GL-
// Havok (third-party physics library): the bounds of a box placed by a
// transform: each axis's half extent turned by the transform, their absolute
// values summed and widened by a tolerance, about the transform's origin.
#include <xmmintrin.h>

static __declspec(align(16)) const unsigned long g_havok_vector_absolute_value_mask[4] = {0x7fffffff, 0x7fffffff, 0x7fffffff, 0x7fffffff};
extern __declspec(align(16)) const unsigned long g_havok_vector_sign_mask[4];

// a rotation's three columns and a translation
struct s_havok_box_bounds_transform
{
	__m128 columns[3];
	__m128 translation;
};

// the lower and upper corners
struct s_havok_transformed_box_bounds
{
	__m128 lower;
	__m128 upper;
};

// Finds the axis-aligned bounds of a rotated and translated box with an added margin.
// @retail 0x2fe350
void __cdecl havok_box_compute_transformed_bounds(void const *query, const __m128 *half_extents, float tolerance, void *out)
{
	s_havok_box_bounds_transform const *transform = (s_havok_box_bounds_transform const *)query;
	s_havok_transformed_box_bounds *bounds = (s_havok_transformed_box_bounds *)out;
	__m128 *upper = &bounds->upper;
	__m128 *lower = &bounds->lower;
	__m128 const h = *half_extents;
	__m128 const absolute = *(__m128 const *)g_havok_vector_absolute_value_mask;
	__m128 z = transform->columns[2];
	__m128 const widen = _mm_set1_ps(tolerance);
	__m128 product = _mm_shuffle_ps(h, h, 0xaa);
	product = _mm_mul_ps(product, z);
	__m128 x = _mm_shuffle_ps(h, h, 0);
	__m128 const y = _mm_shuffle_ps(h, h, 0x55);
	z = _mm_and_ps(product, absolute);
	z = _mm_add_ps(z, widen);
	product = _mm_and_ps(_mm_mul_ps(y, transform->columns[1]), absolute);
	x = _mm_and_ps(_mm_mul_ps(x, transform->columns[0]), absolute);
	*upper = _mm_add_ps(_mm_add_ps(x, product), z);
	*lower = _mm_xor_ps(*upper, *(__m128 const *)g_havok_vector_sign_mask);
	*upper = _mm_add_ps(*upper, transform->translation);
	*lower = _mm_add_ps(*lower, transform->translation);
}
