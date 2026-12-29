// @flags /O2 /GL-
// Converts stored endpoint values back to world bounds and computes the maximum buffer size
// in bytes for the three endpoint lists used by casts. The lists omit grid cells.

#include "physlib_axis_sweep.h"
#include "float_rounding.h"

// Returns the most bytes that physlib_sweep_collect_endpoints can fill: three list headers, each as large
// as s_physlib_sweep_axis, and six endpoints for every box that is not a grid cell, including the sentinel box.
// @retail 0x2e0000
long c_physlib_sweep_size_view::maximum_endpoint_bytes() const
{
	return (element_count - boundary_count) * (k_physlib_sweep_slot_count * (long)sizeof(s_physlib_sweep_endpoint))
		+ k_physlib_sweep_axis_count * (long)sizeof(s_physlib_sweep_axis);
}

// Converts the box's six stored endpoints to world bounds. Both corners subtract the lower offset,
// so the upper corner keeps the extra step that the upper offset added.
// @retail 0x2e0020
void c_physlib_axis_sweep::physlib_sweep_get_box_bounds(s_physlib_sweep_box const *element, s_physlib_bounds *bounds)
{
	__m128 corner;
	// The original stores the third reciprocal alone.
	unrounded_real inverse_x = (unrounded_real)1.0f / scale.m128_f32[0];
	corner.m128_f32[0] = axes[0].data[element->slots[_physlib_sweep_slot_lower_x]].value * inverse_x;
	unrounded_real inverse_y = (unrounded_real)1.0f / scale.m128_f32[1];
	corner.m128_f32[1] = axes[1].data[element->slots[_physlib_sweep_slot_lower_y]].value * inverse_y;
	float inverse_z = PORT_ROUNDED(1.0f / scale.m128_f32[2]);
	corner.m128_f32[2] = axes[2].data[element->slots[_physlib_sweep_slot_lower_z]].value * inverse_z;
	corner.m128_f32[3] = 0.0f;
	__m128 lower = _mm_sub_ps(corner, lower_offset);
	corner.m128_f32[0] = axes[0].data[element->slots[_physlib_sweep_slot_upper_x]].value * inverse_x;
	corner.m128_f32[1] = axes[1].data[element->slots[_physlib_sweep_slot_upper_y]].value * inverse_y;
	corner.m128_f32[2] = axes[2].data[element->slots[_physlib_sweep_slot_upper_z]].value * inverse_z;
	corner.m128_f32[3] = 0.0f;
	__m128 upper = _mm_sub_ps(corner, lower_offset);
	bounds->lower = lower;
	bounds->upper = upper;
}
