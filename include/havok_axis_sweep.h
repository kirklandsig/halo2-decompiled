#ifndef HAVOK_AXIS_SWEEP_H
#define HAVOK_AXIS_SWEEP_H
// Havok (third-party physics library): the three-axis sweep, which finds the pairs of boxes that overlap.
// Box corners are quantized to 16 bits, each axis keeps the endpoints of all boxes sorted, and each box
// records where its endpoints sit. Optional grid cells at even steps along x list the boxes that reach across
// them, so a search can start at the preceding grid boundary instead of at the start of the axis.
#include <xmmintrin.h>
#include "layout_checks.h"
#include "havok_growable_array.h"
#include "havok_sized_reference.h"

void __cdecl havok_axis_sweep_free(void *block);

// A box. `slots` holds the indices of its endpoints in the lists of the axes: lower y, lower z, upper y,
// upper z, lower x, upper x. `owner` is the address of the word that holds the box's index; if its low bit is
// set, the box stands for a grid cell instead, and the rest is the byte offset of that cell in `cells`.
struct s_havok_sweep_box
{
	unsigned short slots[6];
	long owner;
};

struct s_havok_sweep_box_array
{
	HAVOK_GROWABLE_ARRAY_MEMBERS(s_havok_sweep_box)
	s_havok_sweep_box_array() : data(0), size(0), capacity_and_flags(0x80000000) {}
	~s_havok_sweep_box_array()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
			g_havok_block_allocator->release_block(data, (capacity_and_flags & 0x7fffffff) * sizeof(s_havok_sweep_box), 0x12);
	}
};

// One end of a box's interval on an axis: its quantized value, whose low bit is set for the upper end, and
// the index of the box.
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
	HAVOK_GROWABLE_ARRAY_OPERATIONS(s_havok_sweep_endpoint)
	s_havok_sweep_axis();
	~s_havok_sweep_axis()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
			g_havok_block_allocator->release_block(data, (capacity_and_flags & 0x7fffffff) * sizeof(s_havok_sweep_endpoint), 0x12);
	}

	void havok_sweep_axis_insert_interval(long unused, long id, unsigned short low, unsigned short high,
		unsigned short *first_slot, unsigned short *second_slot);
};

// An entry of a range sorted by key, for the search below.
struct s_havok_sweep_sort_entry
{
	unsigned short key;
	unsigned short value;
};

// Finds the first entry of a sorted range whose key is not below the given one.
class c_havok_sweep_endpoint_search
{
public:
	s_havok_sweep_sort_entry *first_not_below(s_havok_sweep_sort_entry *begin, s_havok_sweep_sort_entry *end, unsigned short key) const;
};

HAVOK_GROWABLE_ARRAY(s_havok_indices, unsigned short);

// A grid cell: the index of the box that stands for it, and the indices of the boxes that overlap that box.
struct s_havok_sweep_grid_cell
{
	unsigned short box;
	s_havok_indices boxes;
};

// A pair identifies overlapping boxes by their owners. havok_sweep_query_bounds leaves first null
// because the query supplies only bounds.
struct s_havok_sweep_overlap_pair
{
	long *first;
	long second;
};

HAVOK_GROWABLE_ARRAY(s_havok_sweep_pair_array, s_havok_sweep_overlap_pair);

// A box given by its two corners.
struct s_havok_sweep_bounds
{
	__m128 lower;
	__m128 upper;
};

HAVOK_GROWABLE_ARRAY_ALIGNED(s_havok_aabbs, s_havok_sweep_bounds);

// havok_sweep_queries.cpp stores the three lists of matching endpoints here.
struct s_havok_overlap_endpoints;

// In havok_sweep_casts.cpp the collector receives boxes reached by a moving box or by rays
// that share a starting point.
struct s_havok_sweep_box_cast;
class c_havok_sweep_cast_collector;
struct s_havok_sweep_ray_bundle;

// The high bit of capacity tells the destructor to leave the index storage alone.
struct s_havok_sweep_grid_indices
{
	short *data;
	long size;
	unsigned long capacity;
	s_havok_sweep_grid_indices();
	~s_havok_sweep_grid_indices()
	{
		if ((capacity & 0x80000000) == 0)
		{
			long count = capacity & 0x7fffffff;
			short *block = data;
			c_havok_memory_allocator *allocator = g_havok_block_allocator;
			allocator->release_block(block, count * sizeof(short), 0x12);
		}
	}
};

inline s_havok_sweep_grid_indices::s_havok_sweep_grid_indices() : data(0), size(0), capacity(0x80000000) {}

// The low 16 bits of boundary_endpoint hold the endpoint ID and the high 16 bits hold its value.
struct s_havok_sweep_grid_entry
{
	long boundary_endpoint;
	s_havok_sweep_grid_indices values;
};
struct s_havok_sweep_owner_array;
struct s_havok_clamped_owner_array;

// The sweep. Its virtual functions stand in the order of the original's table. The first box spans the whole
// sweep, so that a search along an axis meets one of its endpoints before it runs off the list; the boxes of
// the grid cells follow. Functions that take `pairs` append the pairs they find to it.
class c_havok_axis_sweep : public c_sized_reference_base
{
public:
	REFERENCED_NEW_WITH_RELEASE(0x1c, void, havok_axis_sweep_free)
	c_havok_axis_sweep(long bounds_minimum, long bounds_maximum, int bits);
	virtual ~c_havok_axis_sweep();

	// added to the lower and upper corners before scaling; the scale takes the sweep's extent to 65532
	__m128 lower_offset;
	__m128 upper_offset;
	__m128 scale;
	s_havok_sweep_box_array elements;
	s_havok_sweep_axis axes[3];
	union { long cells_used; long entry_count; };
	// the cells lie 2 to the power (16 - cell_shift) quantized steps apart on x
	long cell_shift;
	union { s_havok_sweep_grid_cell *cells; s_havok_sweep_grid_entry *entries; };
	// Casts use this signed offset from an integer to the threshold where rounding reaches it.
	float quantization_bias;

	void havok_sweep_get_box_bounds(s_havok_sweep_box const *element, s_havok_sweep_bounds *bounds);
	virtual void havok_sweep_add_box(long *owner, s_havok_sweep_bounds const *bounds, s_havok_sweep_pair_array *pairs);
	virtual void insert_boxes(s_havok_sweep_owner_array const *owners, s_havok_aabbs const *bounds, s_havok_sweep_pair_array *pairs);
	virtual void havok_sweep_remove_box(long *owner, s_havok_sweep_pair_array *pairs);
	virtual void remove_boxes(s_havok_sweep_owner_array const *owners, s_havok_sweep_pair_array *pairs);
	virtual void havok_sweep_move_boxes(long *const *owners, s_havok_sweep_bounds const *bounds, long count, s_havok_sweep_pair_array *added, s_havok_sweep_pair_array *removed);
	virtual void havok_sweep_reorder_boxes();
	virtual void havok_sweep_get_all_bounds(s_havok_aabbs *out);
	virtual void havok_sweep_get_owner_bounds(long const *index, s_havok_sweep_bounds *bounds);
	virtual void havok_sweep_query_bounds(s_havok_sweep_bounds const *bounds, s_havok_sweep_pair_array *pairs);
	virtual void shift_endpoints(__m128 const *offset, __m128 *applied, s_havok_clamped_owner_array *clamped);
	virtual void shift_origin(__m128 const *offset, __m128 *applied, void *clamped);
	virtual void havok_sweep_cast_rays(s_havok_sweep_ray_bundle const *rays, c_havok_sweep_cast_collector *collectors, long collector_stride);
	virtual long entry_total() const;
	virtual void havok_sweep_collect_endpoints(s_havok_sweep_bounds const *bounds, s_havok_overlap_endpoints *out);
	virtual void havok_sweep_cast_box(s_havok_sweep_box_cast const *box_cast, c_havok_sweep_cast_collector *collector);
};

// The same sweep, seen through the two counts that entry_total needs. Its result is a size in bytes: the most
// that havok_sweep_collect_endpoints can fill.
class c_havok_sweep_size_view
{
public:
	char unknown0[0x44];
	long element_count;
	char unknown48[0x28];
	long cells_used;

	long entry_total() const;
};

CHECK_LAYOUT(offsetof(c_havok_axis_sweep, elements.size) == offsetof(c_havok_sweep_size_view, element_count));
CHECK_LAYOUT(offsetof(c_havok_axis_sweep, cells_used) == offsetof(c_havok_sweep_size_view, cells_used));

// The limits between which a scaled corner is clamped, and the bias that moves the integer part of a value to
// fixed bits of its float.
extern __declspec(align(16)) const float g_havok_sweep_quantization_bias[4];
extern __declspec(align(16)) const float g_havok_sweep_box_ceiling[4];
extern __declspec(align(16)) const float g_havok_sweep_coordinate_floor[4];

// The bit arrays hold one bit for each box, 32 to a word.
inline void havok_sweep_toggle_bit(long *bits, long id)
{
	bits[id >> 5] ^= 1 << (id & 31);
}

inline void havok_sweep_clear_bit(long *bits, long id)
{
	bits[id >> 5] &= ~(1 << (id & 31));
}

typedef c_havok_axis_sweep c_havok_world_broadphase;
CHECK_SIZE(c_havok_axis_sweep, 0x80);

c_havok_world_broadphase *__cdecl havok_axis_sweep_create(long lower_corner, long upper_corner, int count);

#endif
