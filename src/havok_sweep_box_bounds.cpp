// @flags /O2 /GL-
// Havok (third-party physics library): a size from a count of 24-byte
// entries after a 0x24-byte header.
#include "havok_axis_sweep.h"

// @retail 0x2e0000
long c_havok_sweep_size_view::entry_total() const
{
	return (element_count - cells_used) * 24 + 0x24;
}

// Computes the world bounds of a box from the values of its six endpoints.
// @retail 0x2e0020
void c_havok_axis_sweep::havok_sweep_get_box_bounds(s_havok_sweep_box const *element, s_havok_sweep_bounds *bounds)
{
	__m128 corner;
#if GAME_BUILD
	typedef double s_havok_sweep_inverse_scale; /* retail keeps the first two inverses on the float unit */
#else
	typedef float s_havok_sweep_inverse_scale;
#endif
	s_havok_sweep_inverse_scale inverse_x = (s_havok_sweep_inverse_scale)1.0f / scale.m128_f32[0];
	corner.m128_f32[0] = axes[0].data[element->slots[4]].value * inverse_x;
	s_havok_sweep_inverse_scale inverse_y = (s_havok_sweep_inverse_scale)1.0f / scale.m128_f32[1];
	corner.m128_f32[1] = axes[1].data[element->slots[0]].value * inverse_y;
	float inverse_z = 1.0f / scale.m128_f32[2];
	corner.m128_f32[2] = axes[2].data[element->slots[1]].value * inverse_z;
	corner.m128_f32[3] = 0.0f;
	__m128 lower = _mm_sub_ps(corner, lower_offset);
	corner.m128_f32[0] = axes[0].data[element->slots[5]].value * inverse_x;
	corner.m128_f32[1] = axes[1].data[element->slots[2]].value * inverse_y;
	corner.m128_f32[2] = axes[2].data[element->slots[3]].value * inverse_z;
	corner.m128_f32[3] = 0.0f;
	__m128 upper = _mm_sub_ps(corner, lower_offset);
	bounds->lower = lower;
	bounds->upper = upper;
}
