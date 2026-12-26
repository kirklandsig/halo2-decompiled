// @flags /O2 /GL-
// The sweep shifts its origin in world units and keeps both corner offsets in step.
#include <xmmintrin.h>
#include "havok_sweep_sorting.h"
#include "havok_axis_sweep.h"

extern __declspec(align(16)) const unsigned long g_havok_vector_sign_mask[4];

// This view of c_havok_axis_sweep reads the three scale components separately.
class c_havok_sweep_origin_view
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void slot_5() {}
	virtual void slot_6() {}
	virtual void slot_7() {}
	virtual void slot_8() {}
	virtual void slot_9() {}
	virtual void shift_endpoints(__m128 const *direction, __m128 *out, void *context) {}

	__m128 lower_offset;
	__m128 upper_offset;
	float scale[3];

	void havok_sweep_move_origin(__m128 const *direction, __m128 *out, void *context);
};

// Shifts the endpoints opposite to the requested origin change and returns the actual origin shift.
// The upper offset stays one quantized step above the lower offset on each axis.
// Each clamp appends an owner or tagged cell offset to context.
// @retail 0x2e0120
void c_havok_sweep_origin_view::havok_sweep_move_origin(__m128 const *direction, __m128 *out, void *context)
{
	__m128 const sign = *(__m128 const *)g_havok_vector_sign_mask;
	__m128 reversed = _mm_xor_ps(*direction, sign);
	__m128 response;
	// Slot 10 shifts the endpoints and returns the rounded displacement in world units.
	shift_endpoints(&reversed, &response, context);
	_mm_store_ps((float *)&lower_offset, _mm_add_ps(lower_offset, response));
	__m128 reciprocal;
	((float *)&reciprocal)[0] = 1.0f / scale[0];
	((float *)&reciprocal)[1] = 1.0f / scale[1];
	((float *)&reciprocal)[2] = 1.0f / scale[2];
	((float *)&reciprocal)[3] = 0.0f;
	upper_offset = _mm_add_ps(lower_offset, reciprocal);
	*out = _mm_xor_ps(response, *(__m128 const *)g_havok_vector_sign_mask);
}

void c_havok_axis_sweep::shift_origin(__m128 const *offset, __m128 *applied, void *clamped)
{
	((c_havok_sweep_origin_view *)this)->havok_sweep_move_origin(offset, applied, clamped);
}
