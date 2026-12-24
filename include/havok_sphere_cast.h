// A segment cast finds where the segment first enters a sphere centred on the local origin.
// The entry fraction includes zero and excludes one. A tangent counts as a miss.
#ifndef HAVOK_SPHERE_CAST_H
#define HAVOK_SPHERE_CAST_H
#include <stddef.h>
#include <xmmintrin.h>

// The cast returns its one-byte result through a hidden pointer.
struct s_havok_sphere_cast_answer
{
	char value;
	s_havok_sphere_cast_answer(bool value_) : value((char)value_) {}
};

struct s_havok_sphere_cast_segment
{
	__m128 start;
	__m128 end;
};

struct s_havok_sphere_ray_hit
{
	__m128 normal;
	long part;
	float fraction;
};

// The cast needs only the start of the sphere object through its radius.
class c_havok_sphere_cast_view
{
public:
	char unknown0[0xc];
	float radius;

	s_havok_sphere_cast_answer havok_sphere_cast_segment(s_havok_sphere_cast_segment const *segment, s_havok_sphere_ray_hit *hit) const;
};

typedef char sphere_2deda0_size_check[sizeof(c_havok_sphere_cast_view) == 0x10 ? 1 : -1];
typedef char sphere_2deda0_radius_check[offsetof(c_havok_sphere_cast_view, radius) == 0xc ? 1 : -1];

#endif
