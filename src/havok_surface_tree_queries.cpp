// @flags /O2 /GL-
// Box and sphere queries collect candidate surface keys from a tree of spatial cells.
// The tree stores commands that test the query in a fixed-point grid and skip branches it misses.

#include <xmmintrin.h>
#include "havok_growable_array.h"
#include "havok_text_stream.h"
#include "havok_convex_search_initialization.h"

struct s_surface_key_array;

// The box transform uses the same three axes and position as c_query_transform::inverse_product.
struct c_query_transform
{
	__m128 axes[3];
	__m128 position;
};

// The masks clear or isolate the sign bit in each component.
static __declspec(align(16)) const unsigned long g_havok_vector_absolute_value_mask[4] = {0x7fffffff, 0x7fffffff, 0x7fffffff, 0x7fffffff};
static __declspec(align(16)) const unsigned long g_havok_vector_sign_mask[4] = {0x80000000, 0x80000000, 0x80000000, 0x80000000};

struct s_query_bounds
{
	__m128 minimum, maximum;
};

// The floating-point unit rounds to the nearest integer in its default mode.
__forceinline int havok_tree_round_bounds_coordinate(float value)
{
	int result;
	__asm
	{
		fld value
		fistp result
	}
	return result;
}

struct s_havok_surface_tree
{
	float origin[3];
	float scale;
	char unknown10[0x30 - 0x10];
	unsigned char nodes[1];
};

// The range uses whole cells relative to the current corner. Depth counts the extra bits
// of precision since the root. The walk adds each leaf offset to the current key base.
struct s_havok_bounds_walk
{
	long upper[3];
	long unknownc;
	long lower[3];
	long unknown1c;
	long corner[3];
	long key_base;
	long depth;
	long values[1];
};

struct __declspec(align(16)) s_havok_cell_range : s_havok_bounds_walk
{
};

class c_havok_tree_bounds_query
{
public:
	s_surface_key_array *keys;
	long unknown4[3];
	long upper[3];
	long unknown1c;
	long lower[3];
	long unknown2c;
	s_havok_surface_tree const *tree;

	void havok_tree_query_bounds(void const *tree, const s_query_bounds *bounds, s_surface_key_array *keys);
	void havok_tree_walk_bounds_cells(s_havok_cell_range const *range, unsigned char const *node);
};

// The box is specified by its half extents and a transform.
class c_havok_tree_box_query : public c_havok_tree_bounds_query
{
public:
	void havok_tree_query_transformed_box(void const *tree, const c_query_transform *matrix, const __m128 *extent, float tolerance, s_surface_key_array *keys);
};

// The walk reports unknown commands on the first standard output and flushes it before stopping.
class c_havok_output_stream_source
{
public:
	virtual void slot_0() {}
	virtual c_havok_text_stream *slot_1() { return 0; }
};

struct c_havok_text_stream_flush_view
{
	long havok_text_stream_flush_target();
};

HAVOK_GROWABLE_ARRAY(s_havok_surface_key_list, long);

// The command stream stores multibyte operands in big-endian order.
#define havok_surface_tree_read_be16(p) (((p)[0] << 8) + (p)[1])
#define havok_surface_tree_read_be24(p) (((((p)[0] << 8) + (p)[1]) << 8) + (p)[2])
#define havok_surface_tree_read_be32(p) (((((((p)[0] << 8) + (p)[1]) << 8) + (p)[2]) << 8) + (p)[3])

inline c_havok_output_stream_source *havok_tree_get_output_streams()
{
	return g_havok_output_streams;
}

// Follow the children that overlap the range and add each leaf offset to the subtree's
// key base to obtain a surface key. When both children qualify, visit the first recursively.
// @retail 0x2ff8b0
void c_havok_tree_bounds_query::havok_tree_walk_bounds_cells(s_havok_cell_range const *range, unsigned char const *node)
{
	s_havok_bounds_walk copy;
	long offset;
	long value;
	long below;
	long above;
	long first_maximum;
	long second_minimum;
	for (;;)
	{
		long const op = *node;
		switch (op)
		{
		// Diagonal splits project the range onto a sum or difference of two or three coordinates.
		case 0x13:
			first_maximum = node[1] * 2;
			second_minimum = node[2] * 2;
			below = range->lower[2] + range->lower[1];
			above = range->upper[2] + range->upper[1];
			goto split;
		case 0x14:
			first_maximum = node[1] * 2 - 0xff;
			second_minimum = node[2] * 2 - 0xff;
			below = range->lower[1] - range->upper[2];
			above = range->upper[1] - range->lower[2];
			goto split;
		case 0x15:
			first_maximum = node[1] * 2;
			second_minimum = node[2] * 2;
			below = range->lower[2] + range->lower[0];
			above = range->upper[2] + range->upper[0];
			goto split;
		case 0x16:
			first_maximum = node[1] * 2 - 0xff;
			second_minimum = node[2] * 2 - 0xff;
			below = range->lower[0] - range->upper[2];
			above = range->upper[0] - range->lower[2];
			goto split;
		case 0x17:
			first_maximum = node[1] * 2;
			second_minimum = node[2] * 2;
			below = range->lower[1] + range->lower[0];
			above = range->upper[1] + range->upper[0];
			goto split;
		case 0x18:
			first_maximum = node[1] * 2 - 0xff;
			second_minimum = node[2] * 2 - 0xff;
			below = range->lower[0] - range->upper[1];
			above = range->upper[0] - range->lower[1];
			goto split;
		case 0x19:
			{
				long const &scaled_first_maximum = node[1] * 3;
				long const &scaled_second_minimum = node[2] * 3;
				first_maximum = scaled_first_maximum;
				second_minimum = scaled_second_minimum;
			}
			below = range->lower[2] + range->lower[1] + range->lower[0];
			above = range->upper[2] + range->upper[1] + range->upper[0];
			goto split;
		case 0x1a:
			{
				long const &scaled_first_maximum = (node[1] - 0x55) * 3;
				long const &scaled_second_minimum = (node[2] - 0x55) * 3;
				first_maximum = scaled_first_maximum;
				second_minimum = scaled_second_minimum;
			}
			below = range->lower[1] - range->upper[2] + range->lower[0];
			above = range->upper[1] - range->lower[2] + range->upper[0];
			goto split;
		case 0x1b:
			{
				long const &scaled_first_maximum = (node[1] - 0x55) * 3;
				long const &scaled_second_minimum = (node[2] - 0x55) * 3;
				first_maximum = scaled_first_maximum;
				second_minimum = scaled_second_minimum;
			}
			below = range->lower[2] - range->upper[1] + range->lower[0];
			above = range->upper[2] - range->lower[1] + range->upper[0];
			goto split;
		case 0x1c:
			{
				long const &scaled_first_maximum = (node[1] - 0xaa) * 3;
				long const &scaled_second_minimum = (node[2] - 0xaa) * 3;
				first_maximum = scaled_first_maximum;
				second_minimum = scaled_second_minimum;
			}
			below = range->lower[0] - range->upper[2] - range->upper[1];
			above = range->upper[0] - range->lower[2] - range->lower[1];
		// The first child ends at node[1] and the second starts at node[2] after projection.
		split:
			node += 4;
			if (above <= second_minimum)
			{
				if (below >= first_maximum)
				{
					return;
				}
				continue;
			}
			{
				long const skip = node[-1];
				if (below >= first_maximum)
				{
					node += skip;
					continue;
				}
				havok_tree_walk_bounds_cells(range, node);
				node += skip;
			}
			continue;

		// These splits test one coordinate directly.
		case 0x10:
		case 0x11:
		case 0x12:
		{
			long const second_start = node[2];
			long const first_end = node[1];
			long const along_below = range->lower[op - 0x10];
			node += 4;
			if (range->upper[op - 0x10] <= second_start)
			{
				if (along_below >= first_end)
				{
					return;
				}
				continue;
			}
			long const skip = node[-1];
			node += skip;
			if (along_below >= first_end)
			{
				continue;
			}
			havok_tree_walk_bounds_cells(range, node - skip);
			continue;
		}

		// A single split plane gives an offset only for the second child.
		case 0x20:
		case 0x21:
		case 0x22:
		{
			long const plane = node[1];
			node += 3;
			if (range->upper[op - 0x20] <= plane)
			{
				continue;
			}
			long const skip = node[-1];
			long const along_below = range->lower[op - 0x20];
			node += skip;
			if (along_below > plane)
			{
				continue;
			}
			havok_tree_walk_bounds_cells(range, node - skip);
			continue;
		}
		// Two split planes come with separate offsets for both children.
		case 0x23:
		case 0x24:
		case 0x25:
		{
			long const low_2 = node[1];
			long const high_2 = node[2];
			long const below_2 = range->lower[op - 0x23];
			long const first_skip = havok_surface_tree_read_be16(node + 3);
			long const above_2 = range->upper[op - 0x23];
			node += 7;
			if (above_2 <= high_2)
			{
				if (below_2 >= low_2)
				{
					return;
				}
				node += first_skip;
				continue;
			}
			long const second_skip = havok_surface_tree_read_be16(node - 2);
			node += second_skip;
			if (below_2 >= low_2)
			{
				continue;
			}
			havok_tree_walk_bounds_cells(range, node - second_skip + first_skip);
			continue;
		}
		// Reject the subtree if the range misses this slab in local cell coordinates.
		case 0x26:
		case 0x27:
		case 0x28:
			if (range->upper[op - 0x26] < node[1])
			{
				return;
			}
			if (range->lower[op - 0x26] >= node[2])
			{
				return;
			}
			node += 3;
			continue;
		// These slab limits use 24-bit coordinates in the full grid.
		case 0x29:
		case 0x2a:
		case 0x2b:
			if (upper[op - 0x29] < havok_surface_tree_read_be24(node + 1))
			{
				return;
			}
			if (lower[op - 0x29] > havok_surface_tree_read_be24(node + 4))
			{
				return;
			}
			node += 7;
			continue;
		case 0x05:
			node += node[1] + 2;
			continue;
		case 0x06:
			node += havok_surface_tree_read_be16(node + 1) + 3;
			continue;
		case 0x07:
			node += havok_surface_tree_read_be24(node + 1) + 4;
			continue;
		case 0x01:
		case 0x02:
		case 0x03:
		case 0x04:
		{
			long const step = op;
			copy.corner[0] = (node[1] + range->corner[0]) << step;
			copy.corner[1] = (node[2] + range->corner[1]) << step;
			copy.corner[2] = (node[3] + range->corner[2]) << step;
			copy.depth = range->depth + step;
			long const shift = 0x10 - copy.depth;
			copy.lower[0] = (lower[0] >> shift) - copy.corner[0];
			copy.lower[1] = (lower[1] >> shift) - copy.corner[1];
			copy.lower[2] = (lower[2] >> shift) - copy.corner[2];
			copy.upper[0] = (upper[0] >> shift) + 1;
			copy.upper[0] -= copy.corner[0];
			copy.upper[1] = (upper[1] >> shift) + 1;
			copy.upper[1] -= copy.corner[1];
			copy.upper[2] = (upper[2] >> shift) + 1;
			copy.upper[2] -= copy.corner[2];
			copy.values[0] = range->values[0];
			copy.key_base = range->key_base;
			range = (s_havok_cell_range const *)&copy;
			node += 4;
			continue;
		}
		case 0x09:
		{
			long const delta = node[1];
			if (range != &copy)
			{
				copy = *range;
				range = (s_havok_cell_range const *)&copy;
			}
			copy.key_base += delta;
			node += 2;
			continue;
		}
		case 0x0a:
		{
			long const delta = havok_surface_tree_read_be16(node + 1);
			if (range != &copy)
			{
				copy = *range;
				range = (s_havok_cell_range const *)&copy;
			}
			copy.key_base += delta;
			node += 3;
			continue;
		}
		case 0x0b:
		{
			long const start = havok_surface_tree_read_be32(node + 1);
			if (range != &copy)
			{
				copy = *range;
				range = (s_havok_cell_range const *)&copy;
			}
			copy.key_base = start;
			node += 5;
			continue;
		}

		// Commands select one of four slots, but the walk saves only the first.
		// As in the original, selecting any other slot writes past the array.
		case 0x60:
		case 0x61:
		case 0x62:
		case 0x63:
		{
			long const byte = node[1];
			node += 2;
			copy.values[op - 0x60] = byte;
			break;
		}
		case 0x64:
		case 0x65:
		case 0x66:
		case 0x67:
			copy.values[op - 0x64] = havok_surface_tree_read_be16(node + 1);
			node += 3;
			break;
		case 0x68:
		case 0x69:
		case 0x6a:
		case 0x6b:
			copy.values[op - 0x68] = havok_surface_tree_read_be32(node + 1);
			node += 5;
			break;
		default:
			havok_tree_get_output_streams()->slot_1()->havok_text_stream_write_formatted("unknown command %i\n", op);
			((c_havok_text_stream_flush_view *)havok_tree_get_output_streams()->slot_1())->havok_text_stream_flush_target();
			*(long *)0 = 0;
			return;
		case 0x00:
			return;
		case 0x50:
			offset = node[1];
			goto found;
		case 0x51:
			offset = havok_surface_tree_read_be16(node + 1);
			goto found;
		case 0x52:
			offset = havok_surface_tree_read_be24(node + 1);
			goto found;
		case 0x53:
			offset = havok_surface_tree_read_be32(node + 1);
			goto found;
		case 0x30: case 0x31: case 0x32: case 0x33: case 0x34: case 0x35: case 0x36: case 0x37:
		case 0x38: case 0x39: case 0x3a: case 0x3b: case 0x3c: case 0x3d: case 0x3e: case 0x3f:
		case 0x40: case 0x41: case 0x42: case 0x43: case 0x44: case 0x45: case 0x46: case 0x47:
		case 0x48: case 0x49: case 0x4a: case 0x4b: case 0x4c: case 0x4d: case 0x4e: case 0x4f:
			offset = op - 0x30;
			goto found;
		}
		value = copy.values[0];
		if (range != &copy)
		{
			copy = *range;
			range = (s_havok_cell_range const *)&copy;
		}
		copy.values[0] = value;
	}
found:
	((s_havok_surface_key_list *)keys)->append(range->key_base + offset);
}

// Project the half extents onto the tree's axes and expand the resulting box by the tolerance
// on each side. Search from the root using these bounds in grid coordinates.
// @retail 0x2fff90
void c_havok_tree_box_query::havok_tree_query_transformed_box(void const *tree_, const c_query_transform *matrix, const __m128 *extent, float tolerance, s_surface_key_array *keys_)
{
	keys = keys_;
	tree = (s_havok_surface_tree const *)tree_;
	__m128 const e = *extent;
	__m128 const magnitude_mask = *(__m128 const *)g_havok_vector_absolute_value_mask;
	__m128 const x = _mm_and_ps(_mm_mul_ps(_mm_shuffle_ps(e, e, 0x00), matrix->axes[0]), magnitude_mask);
	__m128 const y = _mm_and_ps(_mm_mul_ps(_mm_shuffle_ps(e, e, 0x55), matrix->axes[1]), magnitude_mask);
	__m128 const z = _mm_and_ps(_mm_mul_ps(_mm_shuffle_ps(e, e, 0xaa), matrix->axes[2]), magnitude_mask);
	__m128 const tolerances = _mm_set1_ps(tolerance);
	s_query_bounds bounds;
	bounds.maximum = _mm_add_ps(_mm_add_ps(_mm_add_ps(x, y), z), tolerances);
	bounds.minimum = _mm_xor_ps(bounds.maximum, *(__m128 const *)g_havok_vector_sign_mask);
	bounds.maximum = _mm_add_ps(bounds.maximum, matrix->position);
	bounds.minimum = _mm_add_ps(bounds.minimum, matrix->position);
	float const *minimum = (float const *)&bounds.minimum;
	float const *maximum = (float const *)&bounds.maximum;
	lower[0] = havok_tree_round_bounds_coordinate((minimum[0] - tree->origin[0]) * tree->scale) - 1;
	upper[0] = havok_tree_round_bounds_coordinate((maximum[0] - tree->origin[0]) * tree->scale) - 1;
	lower[1] = havok_tree_round_bounds_coordinate((minimum[1] - tree->origin[1]) * tree->scale) - 1;
	upper[1] = havok_tree_round_bounds_coordinate((maximum[1] - tree->origin[1]) * tree->scale) - 1;
	lower[2] = havok_tree_round_bounds_coordinate((minimum[2] - tree->origin[2]) * tree->scale) - 1;
	upper[2] = havok_tree_round_bounds_coordinate((maximum[2] - tree->origin[2]) * tree->scale) - 1;
	s_havok_cell_range range;
	range.lower[0] = lower[0] >> 16;
	range.upper[0] = (upper[0] >> 16) + 1;
	range.lower[1] = lower[1] >> 16;
	range.upper[1] = (upper[1] >> 16) + 1;
	range.lower[2] = lower[2] >> 16;
	range.upper[2] = (upper[2] >> 16) + 1;
	range.corner[0] = 0;
	range.corner[1] = 0;
	range.corner[2] = 0;
	range.key_base = 0;
	range.depth = 0;
	range.values[0] = 0;
	havok_tree_walk_bounds_cells(&range, ((s_havok_surface_tree const *)tree_)->nodes);
}

// Convert both corners to grid coordinates. The root range drops 16 fractional bits
// and extends the upper limit by one cell on each axis.
// @retail 0x300150
void c_havok_tree_bounds_query::havok_tree_query_bounds(void const *tree_, const s_query_bounds *bounds, s_surface_key_array *keys_)
{
	keys = keys_;
	tree = (s_havok_surface_tree const *)tree_;
	float const *minimum = (float const *)&bounds->minimum;
	float const *maximum = (float const *)&bounds->maximum;
	lower[0] = havok_tree_round_bounds_coordinate((minimum[0] - tree->origin[0]) * tree->scale) - 1;
	upper[0] = havok_tree_round_bounds_coordinate((maximum[0] - tree->origin[0]) * tree->scale) - 1;
	lower[1] = havok_tree_round_bounds_coordinate((minimum[1] - tree->origin[1]) * tree->scale) - 1;
	upper[1] = havok_tree_round_bounds_coordinate((maximum[1] - tree->origin[1]) * tree->scale) - 1;
	lower[2] = havok_tree_round_bounds_coordinate((minimum[2] - tree->origin[2]) * tree->scale) - 1;
	upper[2] = havok_tree_round_bounds_coordinate((maximum[2] - tree->origin[2]) * tree->scale) - 1;
	s_havok_cell_range range;
	range.lower[0] = lower[0] >> 16;
	range.upper[0] = (upper[0] >> 16) + 1;
	range.lower[1] = lower[1] >> 16;
	range.upper[1] = (upper[1] >> 16) + 1;
	range.lower[2] = lower[2] >> 16;
	range.upper[2] = (upper[2] >> 16) + 1;
	range.corner[0] = 0;
	range.corner[1] = 0;
	range.corner[2] = 0;
	range.key_base = 0;
	range.depth = 0;
	range.values[0] = 0;
	havok_tree_walk_bounds_cells(&range, ((s_havok_surface_tree const *)tree_)->nodes);
}

// The centre is relative to the current corner in whole cells. The shift counts the grid bits
// discarded at this level. Leaf offsets are relative to the current key base.
struct s_havok_sphere_walk
{
	long centre[3];
	long radius;
	long corner[3];
	long key_base;
	long shift;
	long values[1];
};

// The floating-point unit rounds to the nearest integer in its default mode.
__forceinline int havok_tree_round_sphere_value(float value)
{
	int result;
	__asm
	{
		fld value
		fistp result
	}
	return result;
}

class c_havok_tree_sphere_query
{
public:
	s_surface_key_array *keys;
	long unknown4[3];
	// These coordinates and the radius retain the full precision of the fixed-point grid.
	long centre[3];
	long radius;

	void havok_tree_query_sphere(void const *tree, const __m128 *sphere, s_surface_key_array *keys);
	void havok_tree_walk_sphere_cells(s_havok_sphere_walk const *sphere_state, unsigned char const *node);
};

// Test the sphere against split planes and slabs in each cell. Descending to a finer level
// recomputes the centre and radius from the full grid. Each leaf adds its key to the results.
// @retail 0x300290
void c_havok_tree_sphere_query::havok_tree_walk_sphere_cells(s_havok_sphere_walk const *sphere_state, unsigned char const *node)
{
	s_havok_sphere_walk copy;
	long offset;
	long value;
	long position;
	long extent;
	long first_maximum;
	long second_minimum;
	for (;;)
	{
		unsigned char const code = *node;
		long const op = code;
		switch (op)
		{
		// Diagonal tests enlarge the radius to cover its projection onto two or three axes.
		case 0x13:
			first_maximum = node[1] * 2;
			second_minimum = node[2] * 2;
			position = sphere_state->centre[1] + sphere_state->centre[2];
			extent = sphere_state->radius + (sphere_state->radius >> 1) + 1;
			goto split;
		case 0x14:
			first_maximum = node[1] * 2;
			second_minimum = node[2] * 2;
			position = sphere_state->centre[1] - sphere_state->centre[2] + 0xff;
			extent = sphere_state->radius + (sphere_state->radius >> 1) + 1;
			goto split;
		case 0x15:
			first_maximum = node[1] * 2;
			second_minimum = node[2] * 2;
			position = sphere_state->centre[0] + sphere_state->centre[2];
			extent = sphere_state->radius + (sphere_state->radius >> 1) + 1;
			goto split;
		case 0x16:
			first_maximum = node[1] * 2;
			second_minimum = node[2] * 2;
			position = sphere_state->centre[0] - sphere_state->centre[2] + 0xff;
			extent = sphere_state->radius + (sphere_state->radius >> 1) + 1;
			goto split;
		case 0x17:
			first_maximum = node[1] * 2;
			second_minimum = node[2] * 2;
			position = sphere_state->centre[0] + sphere_state->centre[1];
			extent = sphere_state->radius + (sphere_state->radius >> 1) + 1;
			goto split;
		case 0x18:
			first_maximum = node[1] * 2;
			second_minimum = node[2] * 2;
			position = sphere_state->centre[0] - sphere_state->centre[1] + 0xff;
			extent = sphere_state->radius + (sphere_state->radius >> 1) + 1;
			goto split;
		case 0x19:
			first_maximum = node[1] * 3;
			second_minimum = node[2] * 3;
			position = sphere_state->centre[2] + sphere_state->centre[1] + sphere_state->centre[0];
			extent = sphere_state->radius * 4;
			goto split;
		case 0x1a:
			first_maximum = node[1] * 3;
			second_minimum = node[2] * 3;
			position = sphere_state->centre[1] - sphere_state->centre[2] + sphere_state->centre[0] + 0xff;
			extent = sphere_state->radius * 4;
			goto split;
		case 0x1b:
			first_maximum = node[1] * 3;
			second_minimum = node[2] * 3;
			position = sphere_state->centre[2] - sphere_state->centre[1] + sphere_state->centre[0] + 0xff;
			extent = sphere_state->radius * 4;
			goto split;
		case 0x1c:
			first_maximum = node[1] * 3;
			second_minimum = node[2] * 3;
			position = sphere_state->centre[0] - sphere_state->centre[2] - sphere_state->centre[1] + 0x1fe;
			extent = sphere_state->radius * 4;
			goto split;

		case 0x10:
		case 0x11:
		case 0x12:
			first_maximum = node[1];
			second_minimum = node[2];
			position = sphere_state->centre[op - 0x10];
			extent = sphere_state->radius;
		// If the sphere reaches both children, visit the first recursively and resume at the second.
		split:
		{
			node += 4;
			if (position + extent < second_minimum)
			{
				continue;
			}
			long const skip = node[-1];
			node += skip;
			if (position > first_maximum + extent)
			{
				continue;
			}
			havok_tree_walk_sphere_cells(sphere_state, node - skip);
			continue;
		}

		// A single split plane gives an offset only for the second child.
		case 0x20:
		case 0x21:
		case 0x22:
		{
			long const plane = node[1];
			long const reach = sphere_state->radius;
			position = sphere_state->centre[op - 0x20];
			node += 3;
			if (position + reach < plane)
			{
				continue;
			}
			long const skip = node[-1];
			node += skip;
			if (position > reach + plane + 1)
			{
				continue;
			}
			havok_tree_walk_sphere_cells(sphere_state, node - skip);
			continue;
		}
		// Two split planes come with separate offsets for both children.
		case 0x23:
		case 0x24:
		case 0x25:
		{
			long const second_low = node[1];
			long const first_high = node[2];
			long const along = sphere_state->centre[op - 0x23];
			long const reach = sphere_state->radius;
			long const first_skip = havok_surface_tree_read_be16(node + 3);
			node += 7;
			if (along + reach < first_high)
			{
				node += first_skip;
				continue;
			}
			long const second_skip = havok_surface_tree_read_be16(node - 2);
			node += second_skip;
			if (along > reach + second_low)
			{
				continue;
			}
			havok_tree_walk_sphere_cells(sphere_state, node - second_skip + first_skip);
			continue;
		}
		// Reject the subtree if the sphere misses the slab in local cell coordinates.
		case 0x26:
		case 0x27:
		case 0x28:
		{
			long const along = sphere_state->centre[op - 0x26];
			long const reach = sphere_state->radius;
			if (along + reach < node[1])
			{
				return;
			}
			if (along > node[2] + reach)
			{
				return;
			}
			node += 3;
			continue;
		}
		// These slab limits use 24-bit coordinates in the full grid.
		case 0x29:
		case 0x2a:
		case 0x2b:
		{
			long const along = centre[op - 0x29];
			long const reach = radius;
			unsigned char const *const first = node + 1;
			if (reach + along < havok_surface_tree_read_be24(first))
			{
				return;
			}
			if (along > havok_surface_tree_read_be24(node + 4) + reach)
			{
				return;
			}
			node += 7;
			continue;
		}
		case 0x05:
			node += node[1] + 2;
			continue;
		case 0x06:
			node += havok_surface_tree_read_be16(node + 1) + 3;
			continue;
		case 0x07:
			node += havok_surface_tree_read_be24(node + 1) + 4;
			continue;
		case 0x01:
		case 0x02:
		case 0x03:
		case 0x04:
		{
			long const shift = op;
			copy.shift = sphere_state->shift - shift;
			copy.corner[0] = (node[1] + sphere_state->corner[0]) << shift;
			copy.centre[0] = (centre[0] >> copy.shift) - copy.corner[0];
			copy.corner[1] = (node[2] + sphere_state->corner[1]) << shift;
			copy.centre[1] = (centre[1] >> copy.shift) - copy.corner[1];
			copy.corner[2] = (node[3] + sphere_state->corner[2]) << shift;
			copy.centre[2] = (centre[2] >> copy.shift) - copy.corner[2];
			copy.radius = (radius >> copy.shift) + 1;
			copy.key_base = sphere_state->key_base;
			copy.values[0] = sphere_state->values[0];
			sphere_state = &copy;
			node += 4;
			continue;
		}
		case 0x09:
		{
			long const delta = node[1];
			if (sphere_state != &copy)
			{
				copy = *sphere_state;
				sphere_state = &copy;
			}
			copy.key_base += delta;
			node += 2;
			continue;
		}
		case 0x0a:
		{
			long const delta = havok_surface_tree_read_be16(node + 1);
			if (sphere_state != &copy)
			{
				copy = *sphere_state;
				sphere_state = &copy;
			}
			copy.key_base += delta;
			node += 3;
			continue;
		}
		case 0x0b:
		{
			long const start = havok_surface_tree_read_be32(node + 1);
			if (sphere_state != &copy)
			{
				copy = *sphere_state;
				sphere_state = &copy;
			}
			copy.key_base = start;
			node += 5;
			continue;
		}

		// Commands select one of four slots, but the walk saves only the first.
		// As in the original, selecting any other slot writes past the array.
		case 0x60:
		case 0x61:
		case 0x62:
		case 0x63:
		{
			long const byte = node[1];
			node += 2;
			copy.values[op - 0x60] = byte;
			break;
		}
		case 0x64:
		case 0x65:
		case 0x66:
		case 0x67:
			copy.values[op - 0x64] = havok_surface_tree_read_be16(node + 1);
			node += 3;
			break;
		case 0x68:
		case 0x69:
		case 0x6a:
		case 0x6b:
			copy.values[op - 0x68] = havok_surface_tree_read_be32(node + 1);
			node += 5;
			break;
		default:
			havok_tree_get_output_streams()->slot_1()->havok_text_stream_write_formatted("unknown command %i\n", op);
			((c_havok_text_stream_flush_view *)havok_tree_get_output_streams()->slot_1())->havok_text_stream_flush_target();
			*(long *)0 = 0;
			return;
		case 0x00:
			return;
		case 0x50:
			offset = node[1];
			goto found;
		case 0x51:
			offset = havok_surface_tree_read_be16(node + 1);
			goto found;
		case 0x52:
			offset = havok_surface_tree_read_be24(node + 1);
			goto found;
		case 0x53:
			offset = havok_surface_tree_read_be32(node + 1);
			goto found;
		case 0x30: case 0x31: case 0x32: case 0x33: case 0x34: case 0x35: case 0x36: case 0x37:
		case 0x38: case 0x39: case 0x3a: case 0x3b: case 0x3c: case 0x3d: case 0x3e: case 0x3f:
		case 0x40: case 0x41: case 0x42: case 0x43: case 0x44: case 0x45: case 0x46: case 0x47:
		case 0x48: case 0x49: case 0x4a: case 0x4b: case 0x4c: case 0x4d: case 0x4e: case 0x4f:
			offset = op - 0x30;
			goto found;
		}
		value = copy.values[0];
		if (sphere_state != &copy)
		{
			copy = *sphere_state;
			sphere_state = &copy;
		}
		copy.values[0] = value;
	}
found:
	((s_havok_surface_key_list *)keys)->append(sphere_state->key_base + offset);
}

// The fourth component gives the radius. Convert the sphere to grid coordinates and
// allow one extra cell for the radius when starting at the root.
// @retail 0x3008d0
void c_havok_tree_sphere_query::havok_tree_query_sphere(void const *tree_, const __m128 *sphere, s_surface_key_array *keys_)
{
	s_havok_surface_tree const *tree = (s_havok_surface_tree const *)tree_;
	unsigned char const *const &nodes = tree->nodes;
	keys = keys_;
	float const *sphere_centre = (float const *)sphere;
	centre[0] = havok_tree_round_sphere_value((sphere_centre[0] - tree->origin[0]) * tree->scale) - 1;
	centre[1] = havok_tree_round_sphere_value((sphere_centre[1] - tree->origin[1]) * tree->scale) - 1;
	centre[2] = havok_tree_round_sphere_value((sphere_centre[2] - tree->origin[2]) * tree->scale) - 1;
	radius = havok_tree_round_sphere_value(sphere_centre[3] * tree->scale);
	s_havok_sphere_walk sphere_state;
	sphere_state.centre[0] = centre[0] >> 16;
	sphere_state.centre[1] = centre[1] >> 16;
	sphere_state.centre[2] = centre[2] >> 16;
	sphere_state.radius = (radius >> 16) + 1;
	sphere_state.corner[0] = 0;
	sphere_state.corner[1] = 0;
	sphere_state.corner[2] = 0;
	sphere_state.key_base = 0;
	sphere_state.values[0] = 0;
	sphere_state.shift = 0x10;
	havok_tree_walk_sphere_cells(&sphere_state, nodes);
}

#include "havok_counted_tree.h"

// A shape takes a reference when it acquires the shared tree.
// @retail 0x3009b0
void c_havok_counted_tree::havok_tree_add_reference()
{
    reference_count++;
}
