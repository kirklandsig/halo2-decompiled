/* The broad phase sorts endpoints on three axes to find overlapping bounding boxes.
   A grid along x records which boxes span each boundary so searches can start near the query.
   physlib_axis_sweep_create builds a c_physlib_axis_sweep to manage and query the boxes. */

#ifndef PHYSLIB_AXIS_SWEEP_H
#define PHYSLIB_AXIS_SWEEP_H

#include <xmmintrin.h>
#include "layout_checks.h"
#include "physlib_growable_array.h"
#include "physlib_sized_reference.h"
#include "physlib_query_transform.h"

#define k_physlib_sweep_coordinate_bits 16
/* Largest even coordinate. The upper sentinel on the full axis is one step higher. */
#define k_physlib_sweep_max_coordinate 0xfffc

enum
{
	_physlib_sweep_slot_lower_y = 0,
	_physlib_sweep_slot_lower_z = 1,
	_physlib_sweep_slot_upper_y = 2,
	_physlib_sweep_slot_upper_z = 3,
	_physlib_sweep_slot_lower_x = 4,
	_physlib_sweep_slot_upper_x = 5
};

enum
{
	k_physlib_sweep_axis_count = 3,
	k_physlib_sweep_slot_count = 2 * k_physlib_sweep_axis_count,
	k_physlib_sweep_vector_size = 4,
	k_physlib_sweep_word_shift = 5,
	k_physlib_sweep_word_mask = (1 << k_physlib_sweep_word_shift) - 1
};

/* Release the sweep allocation if construction fails. */
void __cdecl physlib_axis_sweep_free(void *block);

/* A box stores six endpoint slots. A slot is the position of an endpoint in the sorted list of its axis.
   The order is lower y, lower z, upper y, upper z, lower x, upper x.
   owner points to the caller's variable that holds the box index. A set low bit marks the box of a
   grid boundary instead, and the other bits give the byte offset of its cell into cells.
   The sentinel has no owner. s_physlib_sweep_box_owner copies both forms as pointers. */
struct s_physlib_sweep_box
{
	unsigned short slots[k_physlib_sweep_slot_count];
	long owner;
};

/* The sweep owns a packed list of boxes. Removing a box can change another box's index. */
struct s_physlib_sweep_box_array
{
	PHYSLIB_GROWABLE_ARRAY_MEMBERS(s_physlib_sweep_box)
	s_physlib_sweep_box_array() : data(0), size(0), capacity_and_flags(k_physlib_array_unowned_flag) {}
	~s_physlib_sweep_box_array()
	{
		if ((capacity_and_flags & k_physlib_array_unowned_flag) == 0)
			g_physlib_block_allocator->release_block(data,
				(capacity_and_flags & k_physlib_array_capacity_mask) * sizeof(s_physlib_sweep_box),
				k_physlib_array_block_tag);
	}
};

/* An endpoint stores a quantized coordinate and a box index.
   The low bit of the coordinate marks the upper end. When reporting pairs for a batch,
   the sweep also uses this record to hold a lower x slot and a box index. */
struct s_physlib_sweep_endpoint
{
	unsigned short value;
	unsigned short id;
};

/* Remove two endpoints in order, with first < second.
   Move each endpoint after the first gap as one long, preserving the order of the remaining endpoints. */
class c_physlib_endpoint_array_view
{
public:
	long *data;
	int size;

	void remove_two(int first, int second);
};

/* One sorted list of lower and upper endpoints, including a sentinel at each end. */
struct s_physlib_sweep_axis
{
	s_physlib_sweep_endpoint *data;
	long size;
	long capacity_and_flags;
	PHYSLIB_GROWABLE_ARRAY_OPERATIONS(s_physlib_sweep_endpoint)
	s_physlib_sweep_axis();
	~s_physlib_sweep_axis()
	{
		if ((capacity_and_flags & k_physlib_array_unowned_flag) == 0)
			g_physlib_block_allocator->release_block(data,
				(capacity_and_flags & k_physlib_array_capacity_mask) * sizeof(s_physlib_sweep_endpoint),
				k_physlib_array_block_tag);
	}

	/* Insert both endpoints into the sorted axis and write their slots to first_slot and second_slot.
	   Lower ends go last on ties and upper ends go first. The caller updates displaced endpoints' slots. */
	void physlib_sweep_axis_insert_interval(long unused, long id, unsigned short low, unsigned short high,
		unsigned short *first_slot, unsigned short *second_slot);
};

/* Bounds searches and sorts of new endpoints use the endpoint coordinate as the key.
   The sort that orders boxes for batch pair reporting uses the lower x slot instead. */
struct s_physlib_sweep_sort_entry
{
	unsigned short key;
	unsigned short id;
};
CHECK_SIZE(s_physlib_sweep_sort_entry, sizeof(s_physlib_sweep_endpoint));

/* Returns the first entry with key >= target. The scan can pass end.
   Supply a reachable sentinel with key >= target. */
class c_physlib_sweep_endpoint_search
{
public:
	s_physlib_sweep_sort_entry *first_not_below(s_physlib_sweep_sort_entry *begin, s_physlib_sweep_sort_entry *end,
		unsigned short key) const;
};

PHYSLIB_GROWABLE_ARRAY(s_physlib_indices, unsigned short);

/* One boundary of the grid along x. Each boundary has a box of its own in the sweep's list, with its
   own endpoints on x and the sentinel's slots on y and z. box is the index of that box. coordinate is
   its lower x coordinate when the sweep is built. boxes lists the indices of the boxes that span it.
   Queries read those indices as unsigned.
   s_physlib_sweep_grid_entry constructs and releases the same list. */
struct s_physlib_sweep_grid_cell
{
	unsigned short box;
	unsigned short coordinate;
	s_physlib_indices boxes;
};

/* A pair identifies the owners of boxes whose overlap begins, ends or matches a query.
   physlib_sweep_query_bounds leaves first null because the query supplies only bounds. */
struct s_physlib_sweep_overlap_pair
{
	long *first;
	long second;
};

PHYSLIB_GROWABLE_ARRAY(s_physlib_sweep_pair_array, s_physlib_sweep_overlap_pair);

PHYSLIB_GROWABLE_ARRAY_ALIGNED(s_physlib_aabbs, s_physlib_bounds);

/* A bounds search fills one list of matching endpoints per axis. */
struct s_physlib_overlap_endpoints;

/* A cast reports boxes reached by a moving box or by rays that share a starting point. */
struct s_physlib_sweep_box_cast;
class c_physlib_sweep_cast_collector;
struct s_physlib_sweep_ray_bundle;

/* Stores the indices of boxes that span a grid boundary.
   A set high bit in capacity tells the destructor to leave the index storage alone. */
struct s_physlib_sweep_grid_indices
{
	short *data;
	long size;
	unsigned long capacity;
	s_physlib_sweep_grid_indices();
	~s_physlib_sweep_grid_indices()
	{
		if ((capacity & k_physlib_array_unowned_flag) == 0)
		{
			long count = capacity & k_physlib_array_capacity_mask;
			short *block = data;
			c_physlib_memory_allocator *allocator = g_physlib_block_allocator;
			allocator->release_block(block, count * sizeof(short),
				k_physlib_array_block_tag);
		}
	}
};

inline s_physlib_sweep_grid_indices::s_physlib_sweep_grid_indices() : data(0), size(0),
	capacity(k_physlib_array_unowned_flag) {}

/* The constructor and destructor of the sweep see s_physlib_sweep_grid_cell through this view. It owns the
   list and releases it through the signed index array. */
struct s_physlib_sweep_grid_entry
{
	unsigned short box;
	unsigned short coordinate;
	s_physlib_sweep_grid_indices boxes;
};
CHECK_SIZE(s_physlib_sweep_grid_entry, sizeof(s_physlib_sweep_grid_cell));
CHECK_OFFSET(s_physlib_sweep_grid_entry, coordinate, offsetof(s_physlib_sweep_grid_cell, coordinate));
CHECK_OFFSET(s_physlib_sweep_grid_entry, boxes, offsetof(s_physlib_sweep_grid_cell, boxes));

struct s_physlib_sweep_owner_array;
struct s_physlib_clamped_owner_array;

/* The world keeps one sweep. Box zero spans it and supplies the sentinel endpoints.
   Pair queries append to the caller's list. The virtual functions follow the original table order. */
class c_physlib_axis_sweep : public c_sized_reference_base
{
public:
	enum { _physlib_memory_tag_sweep = 0x1c };
	PHYSLIB_REFERENCED_NEW(_physlib_memory_tag_sweep)

	/* Build a sweep between the two world corners with 2^bits intervals along x.
	   Use 0 through 8 bits. More overrun x endpoint storage and invalidate the sentinel reference. */
	c_physlib_axis_sweep(long bounds_minimum_address, long bounds_maximum_address, int bits);
	virtual ~c_physlib_axis_sweep();

	/* Add an offset to a world corner before scaling. Stored boxes and bounds queries use lower_offset for
	   the lower corner and upper_offset, which is one step larger, for the upper corner. Casts use
	   lower_offset for both. scale maps the world extent to 65532 steps. */
	__m128 lower_offset;
	__m128 upper_offset;
	__m128 scale;
	s_physlib_sweep_box_array elements;
	s_physlib_sweep_axis axes[k_physlib_sweep_axis_count];
	long boundary_count;  /* One fewer than the number of x intervals. */
	/* The sweep starts with 2^cell_shift intervals along x, each 2^(16 - cell_shift) steps wide.
	   An x coordinate >> (16 - cell_shift) gives the index of its interval. shift_endpoints moves the
	   endpoints of the grid boxes too but leaves coordinate in each cell unchanged. */
	long cell_shift;
	union
	{
		s_physlib_sweep_grid_cell *cells;
		s_physlib_sweep_grid_entry *entries;
	};
	/* Casts use this signed offset from an integer to the threshold where rounding reaches it. */
	float quantization_bias;

	/* Write the box's lower and upper corners to bounds in world coordinates. The upper corner retains
	   the extra step that upper_offset added. */
	void physlib_sweep_get_box_bounds(s_physlib_sweep_box const *element, s_physlib_bounds *bounds);

	/* Add a box, write its index to owner and append new overlaps.
	   Keep owner's address valid until removal for index updates. */
	virtual void physlib_sweep_add_box(
		long *owner, s_physlib_bounds const *bounds, s_physlib_sweep_pair_array *pairs);

	/* Add one box per owner and append new overlaps. Empty bounds add nothing.
	   Otherwise supply matching bounds by index and keep owner addresses valid until removal. */
	virtual void insert_boxes(
		s_physlib_sweep_owner_array const *owners, s_physlib_aabbs const *bounds, s_physlib_sweep_pair_array *pairs);

	/* Remove one box, report lost overlaps and fill any gap with the last box.
	   The removed owner's index stays unchanged. */
	virtual void physlib_sweep_remove_box(long *owner, s_physlib_sweep_pair_array *pairs);

	/* Remove at least one box. Report lost overlaps, clear the removed owners' indices and update
	   the indices of boxes moved during compaction. */
	virtual void remove_boxes(s_physlib_sweep_owner_array const *owners, s_physlib_sweep_pair_array *pairs);

	/* Move count boxes in the supplied order. Append new overlaps to added and lost overlaps to removed.
	   A pair can appear in both lists as the boxes move. */
	virtual void physlib_sweep_move_boxes(
		long *const *owners, s_physlib_bounds const *bounds, long count, s_physlib_sweep_pair_array *added,
		s_physlib_sweep_pair_array *removed);

	/* Sort by lower x, keeping the sentinel first and updating owner indices. */
	virtual void physlib_sweep_reorder_boxes();

	/* Replace out with world bounds for every entry, including grid boxes and the sentinel. */
	virtual void physlib_sweep_get_all_bounds(s_physlib_aabbs *out);

	/* Write the owner's world bounds to bounds. Read the current box number through index. */
	virtual void physlib_sweep_get_owner_bounds(long const *index, s_physlib_bounds *bounds);

	/* Append matching owner pairs with a null first owner for the query box. */
	virtual void physlib_sweep_query_bounds(s_physlib_bounds const *bounds, s_physlib_sweep_pair_array *pairs);

	/* Shift interior endpoints by the requested offset in world units.
	   Scale and round each component, then clear its low bit.
	   Write the shift in world units to applied before clamping. Endpoints at 0, 1 or
	   at least k_physlib_sweep_max_coordinate stay fixed. Each clamp appends an owner
	   to clamped, including repeats and tagged grid offsets. */
	virtual void shift_endpoints(__m128 const *offset, __m128 *applied, s_physlib_clamped_owner_array *clamped);

	/* Move the origin and write its actual displacement in world units to applied.
	   Shift endpoints the opposite way. clamped receives owners as in shift_endpoints. */
	virtual void shift_origin(__m128 const *offset, __m128 *applied, void *clamped);

	/* Report the boxes each ray meets to its collector, including boxes that contain the shared origin.
	   Use the supplied endpoint lists or the full sweep. Each collector can lower its ray's stopping
	   fraction from one. The stride is in bytes. */
	virtual void physlib_sweep_cast_rays(
		s_physlib_sweep_ray_bundle const *rays, c_physlib_sweep_cast_collector *collectors, long collector_stride);

	/* Returns the maximum number of bytes needed for the three endpoint lists.
	   This includes their headers and sentinel endpoints. Grid boxes contribute no endpoints. */
	virtual long maximum_endpoint_bytes() const;  /* c_physlib_sweep_size_view reads just the two counts. */

	/* Sort matching endpoints between sentinels for casts, omitting grid cells.
	   The final sentinel is 0xfffc even after 0xfffd. Supply one block for headers
	   and endpoints. maximum_endpoint_bytes() gives its maximum size. */
	virtual void physlib_sweep_collect_endpoints(
		s_physlib_bounds const *bounds, s_physlib_overlap_endpoints *lists);

	/* Report initial overlaps with ordinary boxes and overlaps at leading face crossings.
	   A box can recur. The collector can shorten the cast by returning a smaller fraction. */
	virtual void physlib_sweep_cast_box(
		s_physlib_sweep_box_cast const *box_cast, c_physlib_sweep_cast_collector *collector);
};

/* Only the box and boundary counts of c_physlib_axis_sweep enter the endpoint storage calculation. */
class c_physlib_sweep_size_view
{
public:
	char header[0x10];
	float lower_offset[k_physlib_sweep_vector_size];
	float upper_offset[k_physlib_sweep_vector_size];
	float scale[k_physlib_sweep_vector_size];
	s_physlib_sweep_box *boxes;
	long element_count;
	long box_capacity_and_flags;
	char axes[sizeof(s_physlib_sweep_axis) * k_physlib_sweep_axis_count];
	long boundary_count;

	long maximum_endpoint_bytes() const;
};

CHECK_LAYOUT(offsetof(c_physlib_axis_sweep, elements.size) == offsetof(c_physlib_sweep_size_view, element_count));
CHECK_LAYOUT(offsetof(c_physlib_axis_sweep, boundary_count) == offsetof(c_physlib_sweep_size_view, boundary_count));

typedef c_physlib_axis_sweep c_physlib_world_broadphase;
CHECK_SIZE(c_physlib_axis_sweep, 0x80);

/* The floor and ceiling clamp scaled coordinates. After adding the bias, bits 7 through 22 hold
   the low 16 bits of the sum's integer part. The quantization_bias field adjusts cast crossing times. */
extern __declspec(align(16)) const float g_physlib_sweep_quantization_bias[k_physlib_sweep_vector_size];
extern __declspec(align(16)) const float g_physlib_sweep_box_ceiling[k_physlib_sweep_vector_size];
extern __declspec(align(16)) const float g_physlib_sweep_coordinate_floor[k_physlib_sweep_vector_size];

/* Toggle or clear the bit for box id. The arrays hold one bit per box, 32 to a word. */
inline void physlib_sweep_toggle_bit(long *bits, long id)
{
	bits[id >> k_physlib_sweep_word_shift] ^= 1 << (id & k_physlib_sweep_word_mask);
}

inline void physlib_sweep_clear_bit(long *bits, long id)
{
	bits[id >> k_physlib_sweep_word_shift] &= ~(1 << (id & k_physlib_sweep_word_mask));
}

/* Create a sweep between the two world corners. Supply a nonnegative x interval count.
   Positive counts round down to a power of two. Zero gives one interval and no boundaries.
   More than 256 intervals after rounding overrun x storage and invalidate the sentinel reference. */
c_physlib_world_broadphase *__cdecl physlib_axis_sweep_create(
	long bounds_minimum_address, long bounds_maximum_address, int count);

#endif
