/* The broad phase sorts box endpoints on three axes to find overlapping bodies. A grid along x
   records which boxes span each boundary so searches can start near the query.
   The class c_havok_axis_sweep has the operations on boxes and the queries, and havok_axis_sweep_create at
   the end of this file makes one. The records before the class are what it stores and what its queries take. */

#ifndef HAVOK_AXIS_SWEEP_H
#define HAVOK_AXIS_SWEEP_H

#include <xmmintrin.h>
#include "layout_checks.h"
#include "havok_growable_array.h"
#include "havok_sized_reference.h"
#include "havok_query_transform.h"

#define k_havok_sweep_coordinate_bits 16
/* Largest even coordinate. The upper sentinel on the full axis is one step higher. */
#define k_havok_sweep_max_coordinate 0xfffc

enum
{
	_havok_sweep_slot_lower_y = 0,
	_havok_sweep_slot_lower_z = 1,
	_havok_sweep_slot_upper_y = 2,
	_havok_sweep_slot_upper_z = 3,
	_havok_sweep_slot_lower_x = 4,
	_havok_sweep_slot_upper_x = 5
};

enum
{
	k_havok_sweep_axis_count = 3,
	k_havok_sweep_slot_count = 2 * k_havok_sweep_axis_count,
	k_havok_sweep_vector_size = 4,
	k_havok_sweep_word_shift = 5,
	k_havok_sweep_word_mask = (1 << k_havok_sweep_word_shift) - 1
};

/* Release the sweep allocation if construction fails. */
void __cdecl havok_axis_sweep_free(void *block);

/* A sweep box stores endpoint slots in the order lower y, lower z, upper y, upper z, lower x, upper x.
   Its owner points to the box index. A set low bit marks a grid boundary and the other bits give the
   byte offset into cells. s_havok_sweep_box_owner copies either kind of owner as a pointer. */
struct s_havok_sweep_box
{
	unsigned short slots[k_havok_sweep_slot_count];
	long owner;
};

/* The sweep owns a packed list of boxes. Removing a box can change another box's index. */
struct s_havok_sweep_box_array
{
	HAVOK_GROWABLE_ARRAY_MEMBERS(s_havok_sweep_box)
	s_havok_sweep_box_array() : data(0), size(0), capacity_and_flags(k_havok_array_unowned_flag) {}
	~s_havok_sweep_box_array()
	{
		if ((capacity_and_flags & k_havok_array_unowned_flag) == 0)
			g_havok_block_allocator->release_block(data,
				(capacity_and_flags & k_havok_array_capacity_mask) * sizeof(s_havok_sweep_box),
				k_havok_array_block_tag);
	}
};

/* An endpoint stores a quantized coordinate and a box index.
   The low bit of the coordinate marks the upper end. When reporting pairs for a batch,
   the sweep also uses this record to hold a lower x slot and a box index. */
struct s_havok_sweep_endpoint
{
	unsigned short value;
	unsigned short id;
};

/* Removal moves the two words of each s_havok_sweep_endpoint together as one long. */
class c_havok_endpoint_array_view
{
public:
	long *data;
	int size;

	void remove_two(int first, int second);
};

/* One sorted list of lower and upper endpoints, including a sentinel at each end. */
struct s_havok_sweep_axis
{
	s_havok_sweep_endpoint *data;
	long size;
	long capacity_and_flags;
	HAVOK_GROWABLE_ARRAY_OPERATIONS(s_havok_sweep_endpoint)
	s_havok_sweep_axis();
	~s_havok_sweep_axis()
	{
		if ((capacity_and_flags & k_havok_array_unowned_flag) == 0)
			g_havok_block_allocator->release_block(data,
				(capacity_and_flags & k_havok_array_capacity_mask) * sizeof(s_havok_sweep_endpoint),
				k_havok_array_block_tag);
	}

	/* Insert both endpoints into the sorted axis and write their slots to first_slot and second_slot.
	   At a tie, insert a lower end last and an upper end first. */
	void havok_sweep_axis_insert_interval(long unused, long id, unsigned short low, unsigned short high,
		unsigned short *first_slot, unsigned short *second_slot);
};

/* Bounds searches and sorts of new endpoints use the endpoint coordinate as the key.
   The sort that orders boxes for batch pair reporting uses the lower x slot instead. */
struct s_havok_sweep_sort_entry
{
	unsigned short key;
	unsigned short id;
};
CHECK_SIZE(s_havok_sweep_sort_entry, sizeof(s_havok_sweep_endpoint));

/* Finds the first key at least as large as the target. The final scan can pass end and reach the sentinel. */
class c_havok_sweep_endpoint_search
{
public:
	s_havok_sweep_sort_entry *first_not_below(s_havok_sweep_sort_entry *begin, s_havok_sweep_sort_entry *end,
		unsigned short key) const;
};

HAVOK_GROWABLE_ARRAY(s_havok_indices, unsigned short);

/* Queries read the boundary box and the unsigned indices of boxes spanning it.
   s_havok_sweep_grid_entry constructs and releases the same list. */
struct s_havok_sweep_grid_cell
{
	unsigned short box;
	unsigned short coordinate;
	s_havok_indices boxes;
};

/* A pair identifies overlapping boxes by their owners. havok_sweep_query_bounds leaves first null
   because the query supplies only bounds. */
struct s_havok_sweep_overlap_pair
{
	long *first;
	long second;
};

HAVOK_GROWABLE_ARRAY(s_havok_sweep_pair_array, s_havok_sweep_overlap_pair);

HAVOK_GROWABLE_ARRAY_ALIGNED(s_havok_aabbs, s_havok_bounds);

/* A bounds search fills one list of matching endpoints per axis. */
struct s_havok_overlap_endpoints;

/* A cast reports boxes reached by a moving box or by rays that share a starting point. */
struct s_havok_sweep_box_cast;
class c_havok_sweep_cast_collector;
struct s_havok_sweep_ray_bundle;

/* Stores the indices of boxes that span a grid boundary.
   A set high bit in capacity tells the destructor to leave the index storage alone. */
struct s_havok_sweep_grid_indices
{
	short *data;
	long size;
	unsigned long capacity;
	s_havok_sweep_grid_indices();
	~s_havok_sweep_grid_indices()
	{
		if ((capacity & k_havok_array_unowned_flag) == 0)
		{
			long count = capacity & k_havok_array_capacity_mask;
			short *block = data;
			c_havok_memory_allocator *allocator = g_havok_block_allocator;
			allocator->release_block(block, count * sizeof(short),
				k_havok_array_block_tag);
		}
	}
};

inline s_havok_sweep_grid_indices::s_havok_sweep_grid_indices() : data(0), size(0),
	capacity(k_havok_array_unowned_flag) {}

/* The constructor and destructor of the sweep see s_havok_sweep_grid_cell through this view. It owns the
   list and releases it through the signed index array. */
struct s_havok_sweep_grid_entry
{
	unsigned short box;
	unsigned short coordinate;
	s_havok_sweep_grid_indices boxes;
};
CHECK_SIZE(s_havok_sweep_grid_entry, sizeof(s_havok_sweep_grid_cell));
CHECK_OFFSET(s_havok_sweep_grid_entry, coordinate, offsetof(s_havok_sweep_grid_cell, coordinate));
CHECK_OFFSET(s_havok_sweep_grid_entry, boxes, offsetof(s_havok_sweep_grid_cell, boxes));

struct s_havok_sweep_owner_array;
struct s_havok_clamped_owner_array;

/* The world keeps one sweep. Box zero spans it and supplies the sentinel endpoints.
   Pair queries append to the caller's list. The virtual functions follow the original table order. */
class c_havok_axis_sweep : public c_sized_reference_base
{
public:
	enum { _havok_memory_tag_sweep = 0x1c };
	HAVOK_REFERENCED_NEW(_havok_memory_tag_sweep)

	/* Build a three-axis sweep with 2^bits intervals along x. The two addresses point to world corners.
	   More than eight bits overrun the endpoint storage. */
	c_havok_axis_sweep(long bounds_minimum_address, long bounds_maximum_address, int bits);
	virtual ~c_havok_axis_sweep();

	/* Add these offsets before scaling the world extent to 65532 steps. */
	__m128 lower_offset;
	__m128 upper_offset;
	__m128 scale;
	s_havok_sweep_box_array elements;
	s_havok_sweep_axis axes[k_havok_sweep_axis_count];
	long boundary_count;  /* One fewer than the number of x intervals. */
	/* Grid boundaries are spaced 2^(16 - cell_shift) quantized steps apart on x. */
	long cell_shift;
	union
	{
		s_havok_sweep_grid_cell *cells;
		s_havok_sweep_grid_entry *entries;
	};
	/* Casts use this signed offset from an integer to the threshold where rounding reaches it. */
	float quantization_bias;

	/* Convert both endpoints to world coordinates, retaining the extra step at the upper end. */
	void havok_sweep_get_box_bounds(s_havok_sweep_box const *element, s_havok_bounds *bounds);

	/* Write the box index to owner and append new overlaps. */
	virtual void havok_sweep_add_box(
		long *owner, s_havok_bounds const *bounds, s_havok_sweep_pair_array *pairs);

	/* Add one box per owner and append new overlaps to pairs. Each owner takes the bounds at the
	   same index. An empty batch adds nothing. */
	virtual void insert_boxes(
		s_havok_sweep_owner_array const *owners, s_havok_aabbs const *bounds, s_havok_sweep_pair_array *pairs);

	/* Remove one box and report lost overlaps before the last box fills the gap.
	   The removed owner's index stays unchanged. */
	virtual void havok_sweep_remove_box(long *owner, s_havok_sweep_pair_array *pairs);

	/* Remove at least one box. Report lost overlaps, clear the removed owners' indices and update
	   the indices of boxes moved during compaction. */
	virtual void remove_boxes(s_havok_sweep_owner_array const *owners, s_havok_sweep_pair_array *pairs);

	/* Move count boxes in the supplied order. Append new overlaps to added and lost overlaps to removed.
	   A pair can appear in both lists as the boxes move. */
	virtual void havok_sweep_move_boxes(
		long *const *owners, s_havok_bounds const *bounds, long count, s_havok_sweep_pair_array *added,
		s_havok_sweep_pair_array *removed);

	/* Sort by lower x, keeping the sentinel first and updating owner indices. */
	virtual void havok_sweep_reorder_boxes();

	/* Replace out with world bounds for every entry, including grid boxes and the sentinel. */
	virtual void havok_sweep_get_all_bounds(s_havok_aabbs *out);

	/* Write the owner's world bounds to bounds. Read the current box number through index. */
	virtual void havok_sweep_get_owner_bounds(long const *index, s_havok_bounds *bounds);

	/* Append matching owner pairs with a null first owner for the query box. */
	virtual void havok_sweep_query_bounds(s_havok_bounds const *bounds, s_havok_sweep_pair_array *pairs);

	/* Shift the interior endpoints on all three axes by the requested world offset.
	   Endpoints at 0 or 1 or at or above k_havok_sweep_max_coordinate stay fixed.
	   Write the rounded shift in world units to applied before clamping individual endpoints.
	   Each clamp appends an owner to clamped, possibly the same owner again or a tagged grid offset. */
	virtual void shift_endpoints(__m128 const *offset, __m128 *applied, s_havok_clamped_owner_array *clamped);

	/* Shift endpoints in the opposite direction and return the actual change of origin in applied. */
	virtual void shift_origin(__m128 const *offset, __m128 *applied, void *clamped);

	/* Report the boxes each ray meets to its collector, including boxes that contain the shared origin.
	   Each collector sets its own stopping fraction. The stride is in bytes. */
	virtual void havok_sweep_cast_rays(
		s_havok_sweep_ray_bundle const *rays, c_havok_sweep_cast_collector *collectors, long collector_stride);

	/* Returns the maximum number of bytes needed for the three endpoint lists.
	   This includes their headers and sentinel endpoints. Grid boxes contribute no endpoints. */
	virtual long maximum_endpoint_bytes() const;  /* c_havok_sweep_size_view reads just the two counts. */

	/* Build sorted endpoint lists for casts through matching boxes, omitting grid cells.
	   The caller supplies one block for the headers and endpoints. maximum_endpoint_bytes() gives its maximum size. */
	virtual void havok_sweep_collect_endpoints(
		s_havok_bounds const *bounds, s_havok_overlap_endpoints *lists);

	/* Report initial overlaps and face crossings up to the stopping fraction. A box can recur. */
	virtual void havok_sweep_cast_box(
		s_havok_sweep_box_cast const *box_cast, c_havok_sweep_cast_collector *collector);
};

/* Only the box and boundary counts of c_havok_axis_sweep enter the endpoint storage calculation. */
class c_havok_sweep_size_view
{
public:
	char header[0x10];
	float lower_offset[k_havok_sweep_vector_size];
	float upper_offset[k_havok_sweep_vector_size];
	float scale[k_havok_sweep_vector_size];
	s_havok_sweep_box *boxes;
	long element_count;
	long box_capacity_and_flags;
	char axes[sizeof(s_havok_sweep_axis) * k_havok_sweep_axis_count];
	long boundary_count;

	long maximum_endpoint_bytes() const;
};

CHECK_LAYOUT(offsetof(c_havok_axis_sweep, elements.size) == offsetof(c_havok_sweep_size_view, element_count));
CHECK_LAYOUT(offsetof(c_havok_axis_sweep, boundary_count) == offsetof(c_havok_sweep_size_view, boundary_count));

typedef c_havok_axis_sweep c_havok_world_broadphase;
CHECK_SIZE(c_havok_axis_sweep, 0x80);

/* The limits between which a scaled corner is clamped, and the bias that moves the integer part of a value to
   fixed bits of its float. */
extern __declspec(align(16)) const float g_havok_sweep_quantization_bias[k_havok_sweep_vector_size];
extern __declspec(align(16)) const float g_havok_sweep_box_ceiling[k_havok_sweep_vector_size];
extern __declspec(align(16)) const float g_havok_sweep_coordinate_floor[k_havok_sweep_vector_size];

/* Toggle or clear the bit for box id. The arrays hold one bit per box, 32 to a word. */
inline void havok_sweep_toggle_bit(long *bits, long id)
{
	bits[id >> k_havok_sweep_word_shift] ^= 1 << (id & k_havok_sweep_word_mask);
}

inline void havok_sweep_clear_bit(long *bits, long id)
{
	bits[id >> k_havok_sweep_word_shift] &= ~(1 << (id & k_havok_sweep_word_mask));
}

/* Create and return a three-axis sweep between the two world corners at the supplied addresses.
   The requested number of x intervals rounds down to a power of two. Zero gives one interval
   and no grid boundaries. More than 256 intervals after rounding overrun the endpoint storage. */
c_havok_world_broadphase *__cdecl havok_axis_sweep_create(
	long bounds_minimum_address, long bounds_maximum_address, int count);

#endif
