// @flags /O2 /GL- /GX
// The three-axis sweep finds the boxes that overlap in the physics world. Its constructor
// c_havok_axis_sweep::c_havok_axis_sweep, below the arrays, sets up the coordinates, the sorted lists of box
// ends and the grid along x. Havok is a third-party physics library.
// The temporary arrays that the sweep's functions use come first, for elements of 2, 16, 4 and 1 bytes. They
// take their storage from the allocator's stack area. Batch additions, removals and the size query follow the constructor.
#include "havok_sweep_index_arrays.h"
#include "havok_referenced_objects.h"
#include <xmmintrin.h>
#include <new>
#include "havok_axis_sweep.h"
#include "havok_sweep_batches.h"
#include "havok_sweep_search.h"
#include "havok_motion_integration.h"

enum
{
	k_havok_sweep_initial_box_capacity = 0x100,
	k_havok_sweep_initial_endpoint_capacity = 0x202,
	k_havok_sweep_bias_search_steps = 23,
	k_havok_sweep_sentinel_upper_value = 0xfffd
};

#define k_havok_sweep_quantized_ceiling 65532.0f
#define k_havok_sweep_quantized_step 1.52597204e-05f

// Adding 65536 puts the integer part of each scaled coordinate in bits 7 through 22 of the float.
extern __declspec(align(16)) const float g_havok_sweep_quantization_bias[k_havok_sweep_vector_size] = {65536.0f, 65536.0f, 65536.0f, 65536.0f};
extern __declspec(align(16)) const float g_havok_sweep_box_ceiling[k_havok_sweep_vector_size] = {k_havok_sweep_quantized_ceiling, k_havok_sweep_quantized_ceiling, k_havok_sweep_quantized_ceiling, k_havok_sweep_quantized_ceiling};
extern __declspec(align(16)) const float g_havok_sweep_coordinate_floor[k_havok_sweep_vector_size] = {0.0f, 0.0f, 0.0f, 0.0f};

// Defines a temporary array that releases only the storage it owns.
// The high bit of capacity marks borrowed storage. This definition and the next use macros
// to match the original's code.
#define HAVOK_SWEEP_ARRAY(name, T) \
	struct name \
	{ \
		T *data; \
		long size; \
		unsigned long capacity_and_flags; \
		name() : data(0), size(0), capacity_and_flags(k_havok_array_unowned_flag) {} \
		~name() \
		{ \
			if ((capacity_and_flags & k_havok_array_unowned_flag) == 0) \
			{ \
				g_havok_block_allocator->release_block(data, \
					(capacity_and_flags & k_havok_array_capacity_mask) * sizeof(T), \
					k_havok_array_block_tag); \
			} \
		} \
	};

// An array that starts with room for `capacity` elements in the allocator's stack area. If it outgrows that,
// its elements move to a block it owns, which the base class releases. The stack area gets its part back in
// either case.
#define HAVOK_SWEEP_STACK_ARRAY(name, base, T) \
	struct name : base \
	{ \
		T *stack_block; \
		long stack_capacity; \
		name(long capacity); \
		~name(); \
	};

// Takes a block from the top of the allocator's stack area, or from allocate_stack_overflow when too little
// of the area is left. Sizes are rounded up to 16 bytes by the callers.
inline void *havok_sweep_stack_allocate(long size)
{
	c_havok_memory_allocator *memory = g_havok_block_allocator;
	long free = memory->stack_free;
	if (size > free)
	{
		return memory->allocate_stack_overflow(size);
	}
	char *block = memory->stack_cursor;
	memory->stack_cursor = block + size;
	memory->stack_free = free - size;
	return block;
}

// Reserves stack storage for capacity two-byte indices. The array saves the original block and its
// capacity so it can release that block even if the indices move. Its class is in havok_sweep_index_arrays.h.
// @retail 0x2e1850
s_havok_sweep_index_stack::s_havok_sweep_index_stack(long capacity)
{
	void *block = havok_sweep_stack_allocate((capacity * sizeof(short) + k_havok_stack_alignment_mask) & ~k_havok_stack_alignment_mask);
	data = (short *)block;
	capacity_and_flags = capacity | k_havok_array_unowned_flag;
	stack_block = (short *)block;
	stack_capacity = capacity;
}

// @retail 0x2e18e0
s_havok_sweep_index_stack::~s_havok_sweep_index_stack()
{
	g_havok_block_allocator->release_stack(stack_block,
		(stack_capacity * sizeof(short) + k_havok_stack_alignment_mask) & ~k_havok_stack_alignment_mask);
}

HAVOK_SWEEP_ARRAY(s_havok_vector_array, __m128)
HAVOK_SWEEP_STACK_ARRAY(s_havok_stack_vector_array, s_havok_vector_array, __m128)

// @retail 0x2e1980
s_havok_stack_vector_array::s_havok_stack_vector_array(long capacity)
{
	void *block = havok_sweep_stack_allocate((capacity * sizeof(__m128) + k_havok_stack_alignment_mask) & ~k_havok_stack_alignment_mask);
	data = (__m128 *)block;
	capacity_and_flags = capacity | k_havok_array_unowned_flag;
	stack_block = (__m128 *)block;
	stack_capacity = capacity;
}

// @retail 0x2e1a10
s_havok_stack_vector_array::~s_havok_stack_vector_array()
{
	g_havok_block_allocator->release_stack(stack_block,
		(stack_capacity * sizeof(__m128) + k_havok_stack_alignment_mask) & ~k_havok_stack_alignment_mask);
}

// Reserves stack storage for capacity four-byte elements. The class is in havok_sweep_search.h.
// @retail 0x2e1ab0
s_havok_stack_long_array::s_havok_stack_long_array(long capacity)
{
	void *block = havok_sweep_stack_allocate((capacity * sizeof(long) + k_havok_stack_alignment_mask) & ~k_havok_stack_alignment_mask);
	data = (long *)block;
	capacity_and_flags = capacity | k_havok_array_unowned_flag;
	stack_block = (long *)block;
	stack_capacity = capacity;
}

// @retail 0x2e1b40
s_havok_stack_long_array::~s_havok_stack_long_array()
{
	g_havok_block_allocator->release_stack(stack_block,
		(stack_capacity * sizeof(long) + k_havok_stack_alignment_mask) & ~k_havok_stack_alignment_mask);
}

HAVOK_SWEEP_ARRAY(s_havok_byte_array, char)
HAVOK_SWEEP_STACK_ARRAY(s_havok_stack_byte_array, s_havok_byte_array, char)

// @retail 0x2e1be0
s_havok_stack_byte_array::s_havok_stack_byte_array(long capacity)
{
	void *block = havok_sweep_stack_allocate((capacity * sizeof(char) + k_havok_stack_alignment_mask) & ~k_havok_stack_alignment_mask);
	data = (char *)block;
	capacity_and_flags = capacity | k_havok_array_unowned_flag;
	stack_block = (char *)block;
	stack_capacity = capacity;
}

// @retail 0x2e1c70
s_havok_stack_byte_array::~s_havok_stack_byte_array()
{
	g_havok_block_allocator->release_stack(stack_block,
		(stack_capacity * sizeof(char) + k_havok_stack_alignment_mask) & ~k_havok_stack_alignment_mask);
}

extern __declspec(align(16)) const unsigned long g_havok_vector_sign_mask[4];
#define havok_sweep_sign_mask g_havok_vector_sign_mask

// Adds an endpoint at the end of an axis; the caller has already made room for it.
inline void havok_sweep_axis_append_endpoint(s_havok_sweep_axis *axis, s_havok_sweep_endpoint value)
{
	axis->data[axis->size] = value;
	axis->size++;
}

// Sets up a three-axis sweep between the two given corners and divides the x axis into 2^bits parts.
// Each interior boundary has a box with its own x endpoints and shares the sentinel endpoints on y and z.
// Its grid cell lists the boxes that cross that boundary.
// @retail 0x2e1d10
c_havok_axis_sweep::c_havok_axis_sweep(long bounds_minimum_address, long bounds_maximum_address, int bits)
{
	c_havok_axis_sweep *sweep = this;
	s_havok_sweep_axis *x_axis = sweep->axes;
	sweep->elements.ensure_capacity(k_havok_sweep_initial_box_capacity);
	// Measure the signed offset from a whole number to the point where quantization starts to round to it.
	// With no offset and a scale of 1, search for where the upper endpoint jumps from 11 to 13.
	// Its low bit is always set.
	// The upper coordinate is middle + 1, so its offset from 12 is middle - 11.
	// Casts subtract this bias from their scaled starting coordinates.
	{
		sweep->lower_offset = _mm_setzero_ps();
		sweep->upper_offset = _mm_setzero_ps();
		sweep->scale = _mm_set_ps1(1.0f);
		float low = 10.0f;
		float high = 11.0f;
		s_havok_bounds probe;
		s_havok_bounds16 quantized;
		for (int step = 0; step < k_havok_sweep_bias_search_steps; step++)
		{
			float const middle = (low + high) * 0.5f;
			probe.lower = _mm_set_ps1(middle);
			probe.upper = _mm_set_ps1(middle + 1.0f);
			havok_sweep_quantize_box(sweep, probe, quantized);
			if (quantized.high[0] < 12)
			{
				low = middle;
			}
			else
			{
				high = middle;
			}
		}
		sweep->quantization_bias = (low + high) * 0.5f - 11.0f;
	}
	// The real scale takes the space to 0..65532. Upper corners are moved one quantized step further up.
	{
		__m128 const extent = _mm_sub_ps(*(__m128 const *)bounds_maximum_address, *(__m128 const *)bounds_minimum_address);
		__m128 inverse;
		inverse.m128_f32[0] = 1.0f / extent.m128_f32[0];
		inverse.m128_f32[1] = 1.0f / extent.m128_f32[1];
		inverse.m128_f32[2] = 1.0f / extent.m128_f32[2];
		inverse.m128_f32[3] = 0.0f;
		sweep->scale = _mm_set_ps1(k_havok_sweep_quantized_ceiling);
		sweep->scale = _mm_mul_ps(_mm_load_ps(sweep->scale.m128_f32), inverse);
		sweep->lower_offset = _mm_xor_ps(*(__m128 const *)bounds_minimum_address, *(__m128 const *)havok_sweep_sign_mask);
		__m128 const margin = _mm_mul_ps(havok_motion_broadcast_scalar(k_havok_sweep_quantized_step), extent);
		sweep->upper_offset = _mm_add_ps(sweep->lower_offset, margin);
		sweep->scale.m128_f32[3] = 0.0f;
		sweep->lower_offset.m128_f32[3] = 0.0f;
		sweep->upper_offset.m128_f32[3] = 0.0f;
	}
	// Reserve box 0 spanning the whole sweep and append the lower sentinels on all three axes.
	s_havok_sweep_box &sentinel_box = sweep->elements.next_slot();
	sentinel_box.slots[_havok_sweep_slot_lower_x] = sentinel_box.slots[_havok_sweep_slot_lower_y] = sentinel_box.slots[_havok_sweep_slot_lower_z] = 0;
	x_axis->ensure_capacity(k_havok_sweep_initial_endpoint_capacity);
	sweep->axes[1].ensure_capacity(k_havok_sweep_initial_endpoint_capacity);
	sweep->axes[2].ensure_capacity(k_havok_sweep_initial_endpoint_capacity);
	s_havok_sweep_endpoint lower_sentinel;
	lower_sentinel.id = 0;
	lower_sentinel.value = 0;
	havok_sweep_axis_append_endpoint(x_axis, lower_sentinel);
	havok_sweep_axis_append_endpoint(&sweep->axes[1], lower_sentinel);
	havok_sweep_axis_append_endpoint(&sweep->axes[2], lower_sentinel);
	// Allocate the grid cells along x and add a box with x endpoints for each cell boundary.
	sweep->cells = 0;
	sweep->cell_shift = bits;
	sweep->boundary_count = (1 << bits) - 1;
	if (sweep->boundary_count != 0)
	{
		sweep->cells = (s_havok_sweep_grid_cell *)g_havok_block_allocator->allocate(
			sweep->boundary_count * sizeof(s_havok_sweep_grid_cell), _havok_memory_tag_sweep);
	}
	for (long cell = 0; cell < sweep->boundary_count; cell++)
	{
		s_havok_sweep_grid_entry *entry = new (&entries[cell]) s_havok_sweep_grid_entry;
		s_havok_sweep_endpoint endpoint;
		endpoint.id = (unsigned short)sweep->elements.size;
		endpoint.value = (unsigned short)((cell + 1) << (k_havok_sweep_coordinate_bits - sweep->cell_shift));
		entry->box = endpoint.id;
		entry->coordinate = endpoint.value;
		s_havok_sweep_box &cell_box = sweep->elements.next_slot();
		cell_box.slots[_havok_sweep_slot_lower_x] = (unsigned short)sweep->axes[0].size;
		havok_sweep_axis_append_endpoint(x_axis, endpoint);
		endpoint.value |= (long)k_havok_sweep_upper_flag;
		cell_box.slots[_havok_sweep_slot_upper_x] = (unsigned short)sweep->axes[0].size;
		havok_sweep_axis_append_endpoint(x_axis, endpoint);
		// The low bit distinguishes a byte offset into cells from an ordinary owner's address.
		cell_box.owner = (cell * sizeof(s_havok_sweep_grid_cell)) | (int)k_havok_sweep_cell_flag;
		cell_box.slots[_havok_sweep_slot_lower_y] = cell_box.slots[_havok_sweep_slot_lower_z] = 0;
		cell_box.slots[_havok_sweep_slot_upper_y] = cell_box.slots[_havok_sweep_slot_upper_z] = 1;
	}
	// As in the original, with more than eight bits the box array has grown and sentinel_box points into freed storage.
	sentinel_box.slots[_havok_sweep_slot_upper_x] = (unsigned short)sweep->axes[0].size;
	sentinel_box.slots[_havok_sweep_slot_upper_y] = (unsigned short)sweep->axes[1].size;
	sentinel_box.slots[_havok_sweep_slot_upper_z] = (unsigned short)sweep->axes[2].size;
	s_havok_sweep_endpoint upper_sentinel;
	upper_sentinel.id = 0;
	upper_sentinel.value = k_havok_sweep_sentinel_upper_value;
	havok_sweep_axis_append_endpoint(x_axis, upper_sentinel);
	havok_sweep_axis_append_endpoint(&sweep->axes[1], upper_sentinel);
	havok_sweep_axis_append_endpoint(&sweep->axes[2], upper_sentinel);
}

// Adds a batch of boxes, one for each owner, and appends the new overlaps to pairs.
void c_havok_axis_sweep::insert_boxes(s_havok_sweep_owner_array const *owners, s_havok_aabbs const *bounds, s_havok_sweep_pair_array *pairs)
{
	((c_havok_sweep_batches *)this)->havok_sweep_add_box_batch(owners, bounds, pairs);
}

// Removes a batch of boxes and appends the lost overlaps to pairs. Requires at least one box.
// Clears the removed owners' indices and updates those of the boxes that fill the gaps.
void c_havok_axis_sweep::remove_boxes(s_havok_sweep_owner_array const *owners, s_havok_sweep_pair_array *pairs)
{
	((c_havok_sweep_batches *)this)->havok_sweep_remove_box_batch(owners, pairs);
}

// Returns the maximum buffer size in bytes for havok_sweep_collect_endpoints.
long c_havok_axis_sweep::maximum_endpoint_bytes() const
{
	return ((c_havok_sweep_size_view const *)this)->maximum_endpoint_bytes();
}
