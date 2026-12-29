// @flags /O2 /GL-
// Shifts sorted endpoints by a world offset and reports the rounded shift before clamping.
// An endpoint that would move past either limit stops there. Each clamp records the box's
// owner word, which can also be a tagged grid cell offset.
#include "physlib_growable_array.h"
#include "physlib_axis_sweep.h"
#include <xmmintrin.h>

// This view of s_physlib_sweep_box copies the owner to a pointer array, including tagged grid offsets.
struct s_physlib_sweep_box_owner
{
	unsigned short slots[k_physlib_sweep_slot_count];
	void *owner;
};

PHYSLIB_GROWABLE_ARRAY(s_physlib_clamped_owner_array, void *);

// Converts the scaled shift to an integer using the current rounding mode.
__forceinline long physlib_sweep_round_shift(float value)
{
	long result;
	__asm
	{
		fld value
		fistp result
	}
	return result;
}

// This view of c_physlib_axis_sweep reads scale by component and the box array through its owner view.
class c_physlib_endpoint_shifter
{
public:
	char header_and_offsets[0x30]; // The object header, lower_offset and upper_offset.
	float scale[4];
	s_physlib_sweep_box_owner *objects;
	long object_count;
	long object_capacity;
	s_physlib_sweep_axis axes[3];

	void physlib_sweep_shift_all_endpoints(__m128 const *offset, __m128 *applied,
		s_physlib_clamped_owner_array *clamped);
};

// Shifts the endpoints on all three axes and appends the owner of each endpoint it clamps to clamped.
// The applied offset reports the rounded steps in world units before individual endpoints are clamped.
// Clearing the low bit of each step preserves the distinction between lower and upper endpoints.
// Values 0 and 1 and values at or above 0xfffc stay fixed. The same owner can appear more than once.
// @retail 0x2e1640
void c_physlib_endpoint_shifter::physlib_sweep_shift_all_endpoints(__m128 const *offset, __m128 *applied, s_physlib_clamped_owner_array *clamped)
{
	__declspec(align(16)) float shifted[4];
	*(__m128 *)shifted = *offset;
	long steps[3];
	long k;
	for (k = 0; k < 3; k++)
	{
		float const *axis_scale = &scale[k];
		long const step = physlib_sweep_round_shift(shifted[k] * *axis_scale) & ~1;
		steps[k] = step;
		shifted[k] = (float)steps[k] / *axis_scale;
	}
	*applied = *(__m128 *)shifted;
	for (k = 0; k < 3; k++)
	{
		long step = steps[k];
		s_physlib_sweep_axis *axis = &axes[k];
		for (long j = 1; j < axis->size - 1; j++)
		{
			s_physlib_sweep_endpoint *endpoint = &axis->data[j];
			long value = endpoint->value;
			if (value > 1 && value < k_physlib_sweep_max_coordinate)
			{
				long moved = step + value;
				if (moved < 0)
				{
					moved = value & 1;
					clamped->append_copy(objects[endpoint->id].owner);
				}
				else if (moved >= k_physlib_sweep_max_coordinate)
				{
					moved = (value & 1) | k_physlib_sweep_max_coordinate;
					clamped->append_copy(objects[endpoint->id].owner);
				}
				endpoint->value = (unsigned short)moved;
			}
		}
	}
}

void c_physlib_axis_sweep::shift_endpoints(__m128 const *offset, __m128 *applied,
	s_physlib_clamped_owner_array *clamped)
{
	((c_physlib_endpoint_shifter *)this)->physlib_sweep_shift_all_endpoints(offset, applied, clamped);
}
