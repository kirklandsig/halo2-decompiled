// @flags /O2 /GL-
// Havok (third-party physics library): a step of an iterative solver: asks
// for the response against the reversed direction, accumulates it, offsets
// the accumulated value by the reciprocal scales, and returns the response
// reversed.
#include <xmmintrin.h>
#include "axis_sweep_2e1090.h"

extern __declspec(align(16)) const unsigned long g_havok_vector_sign_mask[4];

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
	virtual void respond(__m128 const *direction, __m128 *out, void *context) {}

	__m128 accumulated; // at 0x10: the vtable pointer is padded to the vector alignment
	__m128 offset;
	float scale[3];

	void havok_sweep_move_origin(__m128 const *direction, __m128 *out, void *context);
};

// Shifts all endpoints against the given offset, corrects the offsets and returns the shift applied.
// @retail 0x2e0120
void c_havok_sweep_origin_view::havok_sweep_move_origin(__m128 const *direction, __m128 *out, void *context)
{
	__m128 const sign = *(__m128 const *)g_havok_vector_sign_mask;
	__m128 reversed = _mm_xor_ps(*direction, sign);
	__m128 response;
	respond(&reversed, &response, context);
	_mm_store_ps((float *)&accumulated, _mm_add_ps(accumulated, response));
	__m128 reciprocal;
	((float *)&reciprocal)[0] = 1.0f / scale[0];
	((float *)&reciprocal)[1] = 1.0f / scale[1];
	((float *)&reciprocal)[2] = 1.0f / scale[2];
	((float *)&reciprocal)[3] = 0.0f;
	offset = _mm_add_ps(accumulated, reciprocal);
	*out = _mm_xor_ps(response, *(__m128 const *)g_havok_vector_sign_mask);
}

// an entry sorted by its 16-bit key
struct s_havok_sort_entry
{
	unsigned short key;
	unsigned short value;
};

// the order the sort compares by, an empty object passed by value
struct s_havok_slot_order
{
};

// sorts the 16-bit values from low to high (both included)
// @retail 0x2e01c0
void __cdecl havok_sweep_sort_slots(unsigned short *entries, int low, int high, s_havok_slot_order order)
{
	int j = high;
	int i = low;
	unsigned short pivot = entries[(low + high) >> 1];
	do
	{
		while (entries[i] < pivot)
		{
			i++;
		}
		while (pivot < entries[j])
		{
			j--;
		}
		if (j >= i)
		{
			if (j != i)
			{
				__declspec(align(16)) unsigned short swap = entries[j];
				entries[j] = entries[i];
				entries[i] = swap;
			}
			j--;
			i++;
		}
	} while (i <= j);
	if (low < j)
	{
		havok_sweep_sort_slots(entries, low, j, order);
	}
	if (i < high)
	{
		havok_sweep_sort_slots(entries, i, high, order);
	}
}

struct s_havok_endpoint_order
{
};

// sorts the entries from low to high (both included) by key
// @retail 0x2e0250
void __cdecl havok_sweep_sort_endpoints(s_havok_sort_entry *entries, int low, int high, s_havok_endpoint_order order)
{
	int j = high;
	int i = low;
	s_havok_sort_entry pivot = entries[(low + high) >> 1];
	do
	{
		while (entries[i].key < pivot.key)
		{
			i++;
		}
		while (pivot.key < entries[j].key)
		{
			j--;
		}
		if (j >= i)
		{
			if (j != i)
			{
				__declspec(align(16)) s_havok_sort_entry swap = entries[j];
				entries[j] = entries[i];
				entries[i] = swap;
			}
			j--;
			i++;
		}
	} while (i <= j);
	if (low < j)
	{
		havok_sweep_sort_endpoints(entries, low, j, order);
	}
	if (i < high)
	{
		havok_sweep_sort_endpoints(entries, i, high, order);
	}
}

// sorts the entries from low to high (both included) by key
// @retail 0x2e02d0
void __cdecl havok_sweep_sort_box_order(s_havok_sort_entry *entries, int low, int high, s_havok_endpoint_order context)
{
	int j = high;
	int i = low;
	s_havok_sort_entry pivot = entries[(low + high) >> 1];
	do
	{
		while (entries[i].key < pivot.key)
		{
			i++;
		}
		while (pivot.key < entries[j].key)
		{
			j--;
		}
		if (j >= i)
		{
			if (j != i)
			{
				__declspec(align(16)) s_havok_sort_entry swap = entries[j];
				entries[j] = entries[i];
				entries[i] = swap;
			}
			j--;
			i++;
		}
	} while (i <= j);
	if (low < j)
	{
		havok_sweep_sort_box_order(entries, low, j, context);
	}
	if (i < high)
	{
		havok_sweep_sort_box_order(entries, i, high, context);
	}
}

void c_havok_axis_sweep::shift_origin(__m128 const *offset, __m128 *applied, void *clamped)
{
	((c_havok_sweep_origin_view *)this)->havok_sweep_move_origin(offset, applied, clamped);
}
