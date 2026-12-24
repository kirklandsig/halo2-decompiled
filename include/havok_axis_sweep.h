#ifndef HAVOK_AXIS_SWEEP_H
#define HAVOK_AXIS_SWEEP_H
// Havok (third-party physics library): a three-axis sweep of boxes. Each
// box's corners are quantized to 16 bits; each axis keeps the boxes'
// endpoints sorted, and each box records where its endpoints sit. An
// optional grid of cells, each standing for a box, holds the boxes inside it.
// (src/havok_sweep_all_bounds.cpp, src/havok_sweep_box_membership.cpp, which also removes a box)
#include <xmmintrin.h>
#include <stddef.h>
#include "havok_growable_array.h"
#include "havok_sized_reference.h"

void __cdecl havok_axis_sweep_free(void *block);

// a box: where its endpoints sit on the y and z axes (lower y, lower z,
// upper y, upper z) and on the x axis, and its owner, whose low bit set
// means the owner is a grid cell (the rest its byte offset among the cells)
struct s_havok_sweep_box
{
	unsigned short slots[6];
	long owner;
};

struct s_havok_sweep_box_array
{
	ELEMENTS_2D91D0_MEMBERS(s_havok_sweep_box)
	s_havok_sweep_box_array() : data(0), size(0), capacity_and_flags(0x80000000) {}
	~s_havok_sweep_box_array()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
			g_havok_block_allocator->release_block(data, (capacity_and_flags & 0x7fffffff) * sizeof(s_havok_sweep_box), 0x12);
	}
};

// one end of a box's interval on an axis: its value, whose low bit says
// whether it is the upper end, and the box's index (src/havok_sweep_axis_insert.cpp)
struct s_havok_sweep_endpoint
{
	unsigned short value;
	unsigned short id;
};

struct s_havok_sweep_axis
{
	s_havok_sweep_endpoint *data;
	long size;
	union { long capacity_and_flags; unsigned long capacity; };
	ELEMENTS_2D91D0_OPERATIONS(s_havok_sweep_endpoint)
	s_havok_sweep_axis();
	~s_havok_sweep_axis()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
			g_havok_block_allocator->release_block(data, (capacity_and_flags & 0x7fffffff) * sizeof(s_havok_sweep_endpoint), 0x12);
	}

	void havok_sweep_axis_insert_interval(long unused, long id, unsigned short low, unsigned short high,
		unsigned short *first_slot, unsigned short *second_slot);
};

// the first entry of a sorted range not below a key (src/havok_sweep_queries.cpp)
struct s_havok_sweep_sort_entry
{
	unsigned short key;
	unsigned short value;
};

class c_havok_sweep_endpoint_search
{
public:
	s_havok_sweep_sort_entry *first_not_below(s_havok_sweep_sort_entry *begin, s_havok_sweep_sort_entry *end, unsigned short key) const;
};

// a grid cell: the box standing for it and the boxes it holds
ELEMENTS_2D91D0(s_havok_indices, unsigned short);

struct s_havok_sweep_grid_cell
{
	unsigned short box;
	s_havok_indices boxes;
};

// an overlapping pair: the first box's owner (or none) and the other's
struct s_havok_sweep_overlap_pair
{
	long *first;
	long second;
};

ELEMENTS_2D91D0(s_havok_pairs, s_havok_sweep_overlap_pair);

// a box given by its two corners
struct s_havok_sweep_bounds
{
	__m128 lower;
	__m128 upper;
};

ELEMENTS_2D91D0_ALIGNED(s_havok_aabbs, s_havok_sweep_bounds);

// three lists of endpoints and their storage (src/unknown_2e3370.cpp)
struct s_havok_overlap_endpoints;

// a box swept along a segment, and what takes the boxes it reaches
// (src/havok_sweep_casts.cpp)
struct s_havok_sweep_box_cast;
class c_havok_sweep_cast_collector;
// segments from one point (src/havok_sweep_casts.cpp)
struct s_havok_sweep_ray_bundle;

struct s_havok_sweep_grid_entry;
struct s_havok_sweep_owner_array;
struct s_havok_clamped_owner_array;

// The three-axis sweep installs these operations in retail order at 0x412600.
class c_havok_axis_sweep : public c_sized_reference_base
{
public:
	REFERENCED_NEW_WITH_RELEASE(0x1c, void, havok_axis_sweep_free)
	c_havok_axis_sweep(long arg_0, long arg_1, int bits);
	virtual ~c_havok_axis_sweep();

	// added to the lower and upper corners before scaling
	__m128 lower_offset;
	__m128 upper_offset;
	__m128 scale;
	s_havok_sweep_box_array elements;
	s_havok_sweep_axis axes[3];
	union { long cells_used; long entry_count; };
	long cell_shift;
	union { s_havok_sweep_grid_cell *cells; s_havok_sweep_grid_entry *entries; };
	float quantization_bias;

	void havok_sweep_get_box_bounds(s_havok_sweep_box const *element, s_havok_sweep_bounds *bounds);
	virtual void havok_sweep_add_box(long *owner, s_havok_sweep_bounds const *bounds, s_havok_pairs *pairs);
	virtual void insert_boxes(s_havok_sweep_owner_array const *owners, s_havok_aabbs const *bounds, s_havok_pairs *pairs);
	virtual void havok_sweep_remove_box(long *owner, s_havok_pairs *pairs);
	virtual void remove_boxes(s_havok_sweep_owner_array const *owners, s_havok_pairs *pairs);
	virtual void havok_sweep_move_boxes(long *const *owners, s_havok_sweep_bounds const *bounds, long count, s_havok_pairs *added, s_havok_pairs *removed);
	virtual void havok_sweep_reorder_boxes();
	virtual void havok_sweep_get_all_bounds(s_havok_aabbs *out);
	virtual void havok_sweep_get_owner_bounds(long const *index, s_havok_sweep_bounds *bounds);
	virtual void havok_sweep_query_bounds(s_havok_sweep_bounds const *bounds, s_havok_pairs *pairs);
	virtual void shift_endpoints(__m128 const *offset, __m128 *applied, s_havok_clamped_owner_array *clamped);
	virtual void shift_origin(__m128 const *offset, __m128 *applied, void *clamped);
	virtual void havok_sweep_cast_rays(s_havok_sweep_ray_bundle const *rays, c_havok_sweep_cast_collector *collectors, long collector_stride);
	virtual long entry_total() const;
	virtual void havok_sweep_collect_endpoints(s_havok_sweep_bounds const *bounds, s_havok_overlap_endpoints *out);
	virtual void havok_sweep_cast_box(s_havok_sweep_box_cast const *ray, c_havok_sweep_cast_collector *collector);
};

class c_havok_sweep_size_view
{
public:
	char unknown0[0x44];
	long element_count;
	char unknown48[0x28];
	long cells_used;

	long entry_total() const;
};

typedef char assert_sweep_element_count[(offsetof(c_havok_axis_sweep, elements.size) == offsetof(c_havok_sweep_size_view, element_count)) ? 1 : -1];
typedef char assert_sweep_cell_count[(offsetof(c_havok_axis_sweep, cells_used) == offsetof(c_havok_sweep_size_view, cells_used)) ? 1 : -1];

// the quantizing constants: the corner words' ceiling and floor, and the
// bias that puts a value's integer part in its float's low bits
extern __declspec(align(16)) const float g_havok_sweep_quantization_bias[4];
extern __declspec(align(16)) const float g_havok_sweep_box_ceiling[4];
extern __declspec(align(16)) const float g_havok_sweep_coordinate_floor[4];

inline void havok_sweep_toggle_bit(long *bits, long id)
{
	bits[id >> 5] ^= 1 << (id & 31);
}

inline void havok_sweep_clear_bit(long *bits, long id)
{
	bits[id >> 5] &= ~(1 << (id & 31));
}

#endif
