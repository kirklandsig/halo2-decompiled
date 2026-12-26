// @flags /O2 /GL-
// The sweep converts stored endpoint values back to world bounds and computes the space
// that the endpoints of all boxes other than grid cells need.

#include "havok_axis_sweep.h"
#if GAME_BUILD
#include "float_rounding.h"
#endif

// Returns the most bytes that havok_sweep_collect_endpoints can fill: three list headers, each as large
// as s_havok_sweep_axis, and six endpoints for every box that is not a grid cell, including the sentinel box.
// @retail 0x2e0000
long c_havok_sweep_size_view::maximum_endpoint_bytes() const
{
	return (element_count - boundary_count) * (k_havok_sweep_slot_count * (long)sizeof(s_havok_sweep_endpoint))
		+ k_havok_sweep_axis_count * (long)sizeof(s_havok_sweep_axis);
}

// Converts the box's six stored endpoints to world bounds. Both corners subtract the lower offset,
// so the upper corner keeps the extra step that the upper offset added.
// @retail 0x2e0020
void c_havok_axis_sweep::havok_sweep_get_box_bounds(s_havok_sweep_box const *element, s_havok_bounds *bounds)
{
	__m128 corner;
#if GAME_BUILD
	// The PC build uses double precision to match the x and y reciprocals held in FPU registers.
	typedef double s_havok_sweep_inverse_scale;
#else
	typedef float s_havok_sweep_inverse_scale;
#endif
	s_havok_sweep_inverse_scale inverse_x = (s_havok_sweep_inverse_scale)1.0f / scale.m128_f32[0];
	corner.m128_f32[0] = axes[0].data[element->slots[_havok_sweep_slot_lower_x]].value * inverse_x;
	s_havok_sweep_inverse_scale inverse_y = (s_havok_sweep_inverse_scale)1.0f / scale.m128_f32[1];
	corner.m128_f32[1] = axes[1].data[element->slots[_havok_sweep_slot_lower_y]].value * inverse_y;
#if GAME_BUILD
	// Round the z reciprocal to float before multiplying either endpoint.
	float inverse_z = PORT_ROUNDED(1.0f / scale.m128_f32[2]);
#else
	float inverse_z = 1.0f / scale.m128_f32[2];
#endif
	corner.m128_f32[2] = axes[2].data[element->slots[_havok_sweep_slot_lower_z]].value * inverse_z;
	corner.m128_f32[3] = 0.0f;
	__m128 lower = _mm_sub_ps(corner, lower_offset);
	corner.m128_f32[0] = axes[0].data[element->slots[_havok_sweep_slot_upper_x]].value * inverse_x;
	corner.m128_f32[1] = axes[1].data[element->slots[_havok_sweep_slot_upper_y]].value * inverse_y;
	corner.m128_f32[2] = axes[2].data[element->slots[_havok_sweep_slot_upper_z]].value * inverse_z;
	corner.m128_f32[3] = 0.0f;
	__m128 upper = _mm_sub_ps(corner, lower_offset);
	bounds->lower = lower;
	bounds->upper = upper;
}
