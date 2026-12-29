// @flags /O2 /GL-
// Moves the origin of the sweep, the physics world's sorted list of bounding boxes, by a distance in world units.
// The offsets of its two corners stay in step. c_physlib_axis_sweep::shift_origin, at the end, is the way in.
#include <xmmintrin.h>
#include "physlib_sweep_sorting.h"
#include "physlib_axis_sweep.h"

extern __declspec(align(16)) const unsigned long g_physlib_vector_sign_mask[k_physlib_sweep_vector_size];

// This view of c_physlib_axis_sweep reads the three scale components separately. Its first ten functions only hold the
// places of those that stand before shift_endpoints in physlib_axis_sweep.h, where they have their arguments.
class c_physlib_sweep_origin_view
{
public:
	virtual void destroy() {}
	virtual void add_box() {}
	virtual void insert_boxes() {}
	virtual void remove_box() {}
	virtual void remove_boxes() {}
	virtual void move_boxes() {}
	virtual void reorder_boxes() {}
	virtual void get_all_bounds() {}
	virtual void get_owner_bounds() {}
	virtual void query_bounds() {}
	virtual void shift_endpoints(__m128 const *offset, __m128 *applied, void *clamped) {}

	__m128 lower_offset;
	__m128 upper_offset;
	float scale[k_physlib_sweep_axis_count];

	void physlib_sweep_move_origin(__m128 const *offset, __m128 *applied, void *clamped);
};

// Moves the sweep's origin and writes the actual change in world units to applied.
// The endpoint shifter rounds the reversed offset to quantized steps, not to cells of the grid on x.
// One step is 1 / scale world units. The shifter also clears the low bit of each
// step count. The origin moves by the opposite amount, an even number of steps on each axis.
// The upper corner's offset stays one step above the lower one on each axis.
// Endpoints at 0 or 1 and those at or above 0xfffc stay fixed. The shifter clamps any other
// endpoint that would leave the sweep. Each clamp appends an entry to clamped, an s_physlib_clamped_owner_array.
// An even entry points to the box index. An odd entry identifies a grid cell.
// Clear its low bit to get the byte offset into the sweep's cells array.
// @retail 0x2e0120
void c_physlib_sweep_origin_view::physlib_sweep_move_origin(__m128 const *offset, __m128 *applied, void *clamped)
{
	__m128 const sign = *(__m128 const *)g_physlib_vector_sign_mask;
	__m128 reversed = _mm_xor_ps(*offset, sign);
	__m128 response;
	// This writes the rounded displacement in world units to response.
	shift_endpoints(&reversed, &response, clamped);
	_mm_store_ps(lower_offset.m128_f32, _mm_add_ps(lower_offset, response));
	// Each reciprocal is one quantized step in world units. The fourth lane has no axis.
	__m128 reciprocal;
	reciprocal.m128_f32[0] = 1.0f / scale[0];
	reciprocal.m128_f32[1] = 1.0f / scale[1];
	reciprocal.m128_f32[2] = 1.0f / scale[2];
	reciprocal.m128_f32[3] = 0.0f;
	upper_offset = _mm_add_ps(lower_offset, reciprocal);
	*applied = _mm_xor_ps(response, *(__m128 const *)g_physlib_vector_sign_mask);
}

// Moves the sweep origin and reports the applied displacement and the owner of each clamped endpoint.
// An owner with its low bit set gives a byte offset into cells once that bit is cleared.
// The same owner can appear more than once.
// c_physlib_sweep_origin_view reads the scales of the three axes separately.
void c_physlib_axis_sweep::shift_origin(__m128 const *offset, __m128 *applied, void *clamped)
{
	((c_physlib_sweep_origin_view *)this)->physlib_sweep_move_origin(offset, applied, clamped);
}
