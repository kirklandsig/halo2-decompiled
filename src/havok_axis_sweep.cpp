// @flags /O2 /GL- /GX
// Havok (third-party physics library): the constructor of the three-axis sweep, and the temporary arrays its
// functions use, for elements of 2, 16, 4 and 1 bytes. These arrays take their storage from the allocator's
// stack area.
#include "sweep_short_storage.h"
#include "havok_referenced_objects.h"
#include <xmmintrin.h>
#include <new>
#include "havok_tagged_objects.h"
#include "havok_sweep_batches.h"
#include "havok_sweep_quantization.h"
#include "havok_motion_integration.h"

extern __declspec(align(16)) const float g_havok_sweep_quantization_bias[4] = {65536.0f, 65536.0f, 65536.0f, 65536.0f};
extern __declspec(align(16)) const float g_havok_sweep_box_ceiling[4] = {65532.0f, 65532.0f, 65532.0f, 65532.0f};
extern __declspec(align(16)) const float g_havok_sweep_coordinate_floor[4] = {0.0f, 0.0f, 0.0f, 0.0f};

// An array: its storage, its size and its capacity, whose top bit says that the array does not own the
// storage. Written as a macro, like the next one, to match the original's code.
#define HAVOK_SWEEP_ARRAY(name, T) 	struct name 	{ 		T *data; 		long size; 		unsigned long capacity_and_flags; 		name() : data(0), size(0), capacity_and_flags(0x80000000) {} 		~name() 		{ 			if ((capacity_and_flags & 0x80000000) == 0) 			{ 				g_havok_block_allocator->release_block(data, (capacity_and_flags & 0x7fffffff) * sizeof(T), 0x12); 			} 		} 	};

// An array that starts with room for `capacity` elements in the allocator's stack area. If it outgrows that,
// its elements move to a block it owns, which the base class releases. The stack area gets its part back in
// either case.
#define HAVOK_SWEEP_STACK_ARRAY(name, base, T) 	struct name : base 	{ 		T *stack_block; 		long stack_capacity; 		name(long capacity); 		~name(); 	};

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

// The stack array for 2-byte elements; its class is in sweep_short_storage.h.
// @retail 0x2e1850
s_havok_sweep_index_stack::s_havok_sweep_index_stack(long capacity)
{
	void *block = havok_sweep_stack_allocate((capacity * sizeof(short) + 15) & ~15);
	data = (short *)block;
	capacity_and_flags = capacity | 0x80000000;
	stack_block = (short *)block;
	stack_capacity = capacity;
}

// @retail 0x2e18e0
s_havok_sweep_index_stack::~s_havok_sweep_index_stack()
{
	g_havok_block_allocator->release_stack(stack_block, (stack_capacity * sizeof(short) + 15) & ~15);
}

HAVOK_SWEEP_ARRAY(s_havok_vector_array, __m128)
HAVOK_SWEEP_STACK_ARRAY(s_havok_stack_vector_array, s_havok_vector_array, __m128)

// @retail 0x2e1980
s_havok_stack_vector_array::s_havok_stack_vector_array(long capacity)
{
	void *block = havok_sweep_stack_allocate((capacity * sizeof(__m128) + 15) & ~15);
	data = (__m128 *)block;
	capacity_and_flags = capacity | 0x80000000;
	stack_block = (__m128 *)block;
	stack_capacity = capacity;
}

// @retail 0x2e1a10
s_havok_stack_vector_array::~s_havok_stack_vector_array()
{
	g_havok_block_allocator->release_stack(stack_block, (stack_capacity * sizeof(__m128) + 15) & ~15);
}

HAVOK_SWEEP_ARRAY(s_havok_long_array, long)
HAVOK_SWEEP_STACK_ARRAY(s_havok_stack_long_array, s_havok_long_array, long)

// @retail 0x2e1ab0
s_havok_stack_long_array::s_havok_stack_long_array(long capacity)
{
	void *block = havok_sweep_stack_allocate((capacity * sizeof(long) + 15) & ~15);
	data = (long *)block;
	capacity_and_flags = capacity | 0x80000000;
	stack_block = (long *)block;
	stack_capacity = capacity;
}

// @retail 0x2e1b40
s_havok_stack_long_array::~s_havok_stack_long_array()
{
	g_havok_block_allocator->release_stack(stack_block, (stack_capacity * sizeof(long) + 15) & ~15);
}

HAVOK_SWEEP_ARRAY(s_havok_byte_array, char)
HAVOK_SWEEP_STACK_ARRAY(s_havok_stack_byte_array, s_havok_byte_array, char)

// @retail 0x2e1be0
s_havok_stack_byte_array::s_havok_stack_byte_array(long capacity)
{
	void *block = havok_sweep_stack_allocate((capacity * sizeof(char) + 15) & ~15);
	data = (char *)block;
	capacity_and_flags = capacity | 0x80000000;
	stack_block = (char *)block;
	stack_capacity = capacity;
}

// @retail 0x2e1c70
s_havok_stack_byte_array::~s_havok_stack_byte_array()
{
	g_havok_block_allocator->release_stack(stack_block, (stack_capacity * sizeof(char) + 15) & ~15);
}

extern __declspec(align(16)) const unsigned long g_havok_vector_sign_mask[4];
#define havok_sweep_sign_mask g_havok_vector_sign_mask

// Adds an endpoint at the end of an axis; the caller has already made room for it.
inline void havok_sweep_axis_append_endpoint(s_havok_sweep_axis *axis, s_havok_sweep_endpoint value)
{
	axis->data[axis->size] = value;
	axis->size++;
}

// Sets up a sweep over the space between two corners, given by the addresses of their vectors, with 2 to the
// power `bits`, less one, grid cells along x. It holds the box that spans it all and one box for each cell,
// which has endpoints of its own on x only.
// @retail 0x2e1d10
c_havok_axis_sweep::c_havok_axis_sweep(long bounds_minimum, long bounds_maximum, int bits)
{
	c_havok_axis_sweep *sweep = (c_havok_axis_sweep *)this;
	s_havok_sweep_axis *axis = sweep->axes;
	sweep->elements.ensure_capacity(0x100);
	// Find where the upper endpoint jumps from 11 to 13. Its low bit is always set.
	// The difference between the input at that threshold and 12 gives the rounding bias for casts.
	{
		sweep->lower_offset = _mm_setzero_ps();
		sweep->upper_offset = _mm_setzero_ps();
		sweep->scale = _mm_set_ps1(1.0f);
		float low = 10.0f;
		float high = 11.0f;
		s_havok_sweep_bounds probe;
		s_havok_bounds16 quantized;
		for (int step = 0; step < 23; step++)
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
		__m128 const extent = _mm_sub_ps(*(__m128 const *)bounds_maximum, *(__m128 const *)bounds_minimum);
		__m128 inverse;
		inverse.m128_f32[0] = 1.0f / extent.m128_f32[0];
		inverse.m128_f32[1] = 1.0f / extent.m128_f32[1];
		inverse.m128_f32[2] = 1.0f / extent.m128_f32[2];
		inverse.m128_f32[3] = 0.0f;
		sweep->scale = _mm_set_ps1(65532.0f);
		sweep->scale = _mm_mul_ps(_mm_load_ps(sweep->scale.m128_f32), inverse);
		sweep->lower_offset = _mm_xor_ps(*(__m128 const *)bounds_minimum, *(__m128 const *)havok_sweep_sign_mask);
		__m128 const margin = _mm_mul_ps(havok_motion_broadcast_scalar(1.52597204e-05f), extent);
		sweep->upper_offset = _mm_add_ps(sweep->lower_offset, margin);
		sweep->scale.m128_f32[3] = 0.0f;
		sweep->lower_offset.m128_f32[3] = 0.0f;
		sweep->upper_offset.m128_f32[3] = 0.0f;
	}
	s_havok_sweep_box &first = sweep->elements.next_slot();
	first.slots[4] = first.slots[0] = first.slots[1] = 0;
	axis->ensure_capacity(0x202);
	sweep->axes[1].ensure_capacity(0x202);
	sweep->axes[2].ensure_capacity(0x202);
	s_havok_sweep_endpoint start;
	start.id = 0;
	start.value = 0;
	havok_sweep_axis_append_endpoint(axis, start);
	havok_sweep_axis_append_endpoint(&sweep->axes[1], start);
	havok_sweep_axis_append_endpoint(&sweep->axes[2], start);
	sweep->cells = 0;
	sweep->cell_shift = bits;
	sweep->cells_used = (1 << bits) - 1;
	if (sweep->cells_used != 0)
	{
		sweep->cells = (s_havok_sweep_grid_cell *)g_havok_block_allocator->allocate(sweep->cells_used * sizeof(s_havok_sweep_grid_cell), 0x1c);
	}
	for (long cell = 0; cell < sweep->cells_used; cell++)
	{
		s_havok_sweep_grid_entry *entry = new (&entries[cell]) s_havok_sweep_grid_entry;
		s_havok_sweep_endpoint endpoint;
		endpoint.id = (unsigned short)sweep->elements.size;
		endpoint.value = (unsigned short)((cell + 1) << (16 - sweep->cell_shift));
		((unsigned short *)&entry->boundary_endpoint)[0] = endpoint.id;
		((unsigned short *)&entry->boundary_endpoint)[1] = endpoint.value;
		s_havok_sweep_box &element = sweep->elements.next_slot();
		element.slots[4] = (unsigned short)sweep->axes[0].size;
		havok_sweep_axis_append_endpoint(axis, endpoint);
		endpoint.value |= 1;
		element.slots[5] = (unsigned short)sweep->axes[0].size;
		havok_sweep_axis_append_endpoint(axis, endpoint);
		element.owner = (cell * sizeof(s_havok_sweep_grid_cell)) | 1;
		element.slots[0] = element.slots[1] = 0;
		element.slots[2] = element.slots[3] = 1;
	}
	first.slots[5] = (unsigned short)sweep->axes[0].size;
	first.slots[2] = (unsigned short)sweep->axes[1].size;
	first.slots[3] = (unsigned short)sweep->axes[2].size;
	s_havok_sweep_endpoint end;
	end.id = 0;
	end.value = 0xfffd;
	havok_sweep_axis_append_endpoint(axis, end);
	havok_sweep_axis_append_endpoint(&sweep->axes[1], end);
	havok_sweep_axis_append_endpoint(&sweep->axes[2], end);
}

void c_havok_axis_sweep::insert_boxes(s_havok_sweep_owner_array const *owners, s_havok_aabbs const *bounds, s_havok_sweep_pair_array *pairs)
{
	((c_havok_sweep_batches *)this)->havok_sweep_add_box_batch(owners, bounds, pairs);
}

void c_havok_axis_sweep::remove_boxes(s_havok_sweep_owner_array const *owners, s_havok_sweep_pair_array *pairs)
{
	((c_havok_sweep_batches *)this)->havok_sweep_remove_box_batch(owners, pairs);
}

long c_havok_axis_sweep::entry_total() const
{
	return ((c_havok_sweep_size_view const *)this)->entry_total();
}
