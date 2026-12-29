// @flags /O2 /GL-
// The box and sphere queries of a collision shape that indexes its children in a search tree of spatial cells.
// A key identifies a child shape. Each query appends the keys of the children that may touch the box or
// the sphere to the caller's array.
// physlib_tree_query_bounds takes an axis-aligned box and physlib_tree_query_transformed_box
// takes a box in another frame. Both call physlib_tree_walk_bounds_cells.
// physlib_tree_query_sphere calls physlib_tree_walk_sphere_cells. Both walks interpret commands
// on a fixed-point grid with 16 fractional bits and skip branches the query misses.
// Each leaf gives a key. In both walks the label split chooses the children of a diagonal split,
// and the label found appends the key at the end of a branch.
// physlib_tree_add_reference at the end lets shapes share the tree.

#include "physlib_tree_commands.h"
#include <xmmintrin.h>
#include "physlib_shuffle_orders.h"
#include "physlib_growable_array.h"
#include "physlib_text_stream.h"
#include "physlib_output_streams.h"
#include "physlib_query_transform.h"
#include "physlib_tree_shape_key_queries.h"
#include "physlib_counted_tree.h"
#include "physlib_multisphere_query.h"
#include "sphere_box_contact.h"

// The full grid divides each step of the root cell into 2 to the power of this.
enum { k_physlib_grid_fraction_bits = 16 };
// The three-axis split test uses this many radii on either side of the projected center.
#define k_physlib_grid_diagonal_radius_scale 4

// physlib_tree_query_transformed_box reads each mask as a vector of four words.
// The first mask clears each sign bit with AND. The second flips each sign bit with XOR.
static __declspec(align(16)) const unsigned long g_physlib_vector_absolute_value_mask[k_physlib_matrix_lane_count] =
{
	k_physlib_float_magnitude_mask, k_physlib_float_magnitude_mask,
	k_physlib_float_magnitude_mask, k_physlib_float_magnitude_mask
};
static __declspec(align(16)) const unsigned long g_physlib_vector_sign_mask[k_physlib_matrix_lane_count] =
{
	k_physlib_float_sign_mask, k_physlib_float_sign_mask,
	k_physlib_float_sign_mask, k_physlib_float_sign_mask
};

// Converts a grid coordinate to an integer using the current rounding mode.
// The floating-point unit rounds to the nearest integer in its default mode.
__forceinline int physlib_tree_round_bounds_coordinate(float value)
{
	int result;
	__asm
	{
		fld value
		fistp result
	}
	return result;
}

// Box and sphere queries use the scalar origin and scale of c_physlib_counted_tree and skip its
// reference count to reach the nodes.
struct s_physlib_surface_tree
{
	float origin[k_physlib_grid_axis_count];
	float scale;
	char before_reference_count[0x24 - 0x10]; // Includes the tree size at 0x20 in c_physlib_counted_tree.
	long reference_count;
	char before_nodes[0x30 - 0x28];
	unsigned char nodes[1];
};

// The state of the box walk on one branch. The range counts steps of the current precision from
// the current corner. A cell spans 255 of these steps along an axis. The upper end lies one step
// past the last one that the box reaches. Depth counts the extra bits of precision since the root.
// The walk adds each leaf offset to the current key base. It carries values down the branch, but
// no query here uses them.
struct s_physlib_bounds_walk
{
	long upper[k_physlib_grid_axis_count];
	long unused_upper_lane;
	long lower[k_physlib_grid_axis_count];
	long unused_lower_lane;
	long corner[k_physlib_grid_axis_count];
	long key_base;
	long depth;
	long values[PHYSLIB_TREE_VALUE_SLOTS];
};

// The same state on a 16-byte boundary. The two box queries start the walk with one.
struct __declspec(align(16)) s_physlib_cell_range : s_physlib_bounds_walk
{
};

// The state of a box query. Its upper and lower ends keep the full precision of the fixed-point grid.
// Each rescale command derives the coarser range in s_physlib_bounds_walk from them.
class c_physlib_tree_bounds_query
{
public:
	s_surface_key_array *keys;
	long before_upper_bounds[3]; // Nothing here uses these words.
	long upper[k_physlib_grid_axis_count];
	long unused_upper_lane;
	long lower[k_physlib_grid_axis_count];
	long unused_lower_lane;
	s_physlib_surface_tree const *tree;

	void physlib_tree_query_bounds(void const *tree, const s_query_bounds *bounds, s_surface_key_array *keys);
	void physlib_tree_walk_bounds_cells(s_physlib_cell_range const *range, unsigned char const *node);
};

// The query for a box in another frame. The caller gives its half extents and the transform from the box's
// frame to the tree's.
class c_physlib_tree_box_query : public c_physlib_tree_bounds_query
{
public:
	void physlib_tree_query_transformed_box(void const *tree, const c_query_transform *matrix, const __m128 *half_extents, float tolerance, s_surface_key_array *keys);
};

// The caller supplies a capacity word after the pointer and count in s_surface_key_array.
// Both walks use this longer view to append keys at the found label.
PHYSLIB_GROWABLE_ARRAY(s_physlib_surface_key_list, long);

// The command stream stores multibyte operands in big-endian order.
#define physlib_surface_tree_read_be16(p) (((p)[0] << 8) + (p)[1])
#define physlib_surface_tree_read_be24(p) (((((p)[0] << 8) + (p)[1]) << 8) + (p)[2])
#define physlib_surface_tree_read_be32(p) (((((((p)[0] << 8) + (p)[1]) << 8) + (p)[2]) << 8) + (p)[3])

// Returns the streams used to report an unknown tree command.
inline c_physlib_output_stream_source *physlib_tree_get_output_streams()
{
	return g_physlib_output_streams;
}

// Appends candidate child keys for the box by following branches that overlap its range.
// Each key is the subtree's key base plus the leaf offset. When both children qualify,
// the walk visits the first recursively.
// @retail 0x2ff8b0
void c_physlib_tree_bounds_query::physlib_tree_walk_bounds_cells(s_physlib_cell_range const *range,
	unsigned char const *node)
{
	// The local copy holds the same fields as the aligned range passed to child calls.
	// The cast gives child calls the aligned view of this branch's private copy.
	s_physlib_bounds_walk copy;
	long offset;
	long value;
	long below;
	long above;
	long first_maximum;
	long second_minimum;
	// Cases that continue the walk move node past the command and its operands.
	// A skip counts bytes from there to a child.
	for (;;)
	{
		long const op = *node;
		switch (op)
		{
		// Diagonal splits project the range onto a sum or difference of two or three coordinates.
		// The projected range runs from below to above. The first child ends at first_maximum and
		// the second begins at second_minimum.
		case _physlib_tree_command_split_y_plus_z:
			first_maximum = node[1] * 2;
			second_minimum = node[2] * 2;
			below = range->lower[2] + range->lower[1];
			above = range->upper[2] + range->upper[1];
			goto split;
		case _physlib_tree_command_split_y_minus_z:
			first_maximum = node[1] * 2 - k_physlib_grid_cell_span;
			second_minimum = node[2] * 2 - k_physlib_grid_cell_span;
			below = range->lower[1] - range->upper[2];
			above = range->upper[1] - range->lower[2];
			goto split;
		case _physlib_tree_command_split_x_plus_z:
			first_maximum = node[1] * 2;
			second_minimum = node[2] * 2;
			below = range->lower[2] + range->lower[0];
			above = range->upper[2] + range->upper[0];
			goto split;
		case _physlib_tree_command_split_x_minus_z:
			first_maximum = node[1] * 2 - k_physlib_grid_cell_span;
			second_minimum = node[2] * 2 - k_physlib_grid_cell_span;
			below = range->lower[0] - range->upper[2];
			above = range->upper[0] - range->lower[2];
			goto split;
		case _physlib_tree_command_split_x_plus_y:
			first_maximum = node[1] * 2;
			second_minimum = node[2] * 2;
			below = range->lower[1] + range->lower[0];
			above = range->upper[1] + range->upper[0];
			goto split;
		case _physlib_tree_command_split_x_minus_y:
			first_maximum = node[1] * 2 - k_physlib_grid_cell_span;
			second_minimum = node[2] * 2 - k_physlib_grid_cell_span;
			below = range->lower[0] - range->upper[1];
			above = range->upper[0] - range->lower[1];
			goto split;
		// These splits project onto diagonals between opposite cell corners.
		case _physlib_tree_command_split_x_plus_y_plus_z:
			{
				long const &scaled_first_maximum = node[1] * 3;
				long const &scaled_second_minimum = node[2] * 3;
				first_maximum = scaled_first_maximum;
				second_minimum = scaled_second_minimum;
			}
			below = range->lower[2] + range->lower[1] + range->lower[0];
			above = range->upper[2] + range->upper[1] + range->upper[0];
			goto split;
		case _physlib_tree_command_split_x_plus_y_minus_z:
			{
				long const &scaled_first_maximum = (node[1] - k_physlib_grid_third_cell_span) * 3;
				long const &scaled_second_minimum = (node[2] - k_physlib_grid_third_cell_span) * 3;
				first_maximum = scaled_first_maximum;
				second_minimum = scaled_second_minimum;
			}
			below = range->lower[1] - range->upper[2] + range->lower[0];
			above = range->upper[1] - range->lower[2] + range->upper[0];
			goto split;
		case _physlib_tree_command_split_x_minus_y_plus_z:
			{
				long const &scaled_first_maximum = (node[1] - k_physlib_grid_third_cell_span) * 3;
				long const &scaled_second_minimum = (node[2] - k_physlib_grid_third_cell_span) * 3;
				first_maximum = scaled_first_maximum;
				second_minimum = scaled_second_minimum;
			}
			below = range->lower[2] - range->upper[1] + range->lower[0];
			above = range->upper[2] - range->lower[1] + range->upper[0];
			goto split;
		case _physlib_tree_command_split_x_minus_y_minus_z:
			{
				long const &scaled_first_maximum = (node[1] - k_physlib_grid_two_thirds_cell_span) * 3;
				long const &scaled_second_minimum = (node[2] - k_physlib_grid_two_thirds_cell_span) * 3;
				first_maximum = scaled_first_maximum;
				second_minimum = scaled_second_minimum;
			}
			below = range->lower[0] - range->upper[2] - range->upper[1];
			above = range->upper[0] - range->lower[2] - range->lower[1];
		// Each limit is the encoded byte times the number of axes, less 255 per subtracted coordinate.
		split:
			node += 4;
			// A box between the two limits can miss both children.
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
				physlib_tree_walk_bounds_cells(range, node);
				node += skip;
			}
			continue;

		// These splits test one coordinate directly.
		case _physlib_tree_command_split_x:
		case _physlib_tree_command_split_y:
		case _physlib_tree_command_split_z:
		{
			long const second_start = node[2];
			long const first_end = node[1];
			long const along_below = range->lower[op - _physlib_tree_command_split_x];
			node += 4;
			if (range->upper[op - _physlib_tree_command_split_x] <= second_start)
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
			physlib_tree_walk_bounds_cells(range, node - skip);
			continue;
		}

		// A single split plane gives an offset only for the second child.
		case _physlib_tree_command_split_x_plane:
		case _physlib_tree_command_split_y_plane:
		case _physlib_tree_command_split_z_plane:
		{
			long const plane = node[1];
			node += 3;
			if (range->upper[op - _physlib_tree_command_split_x_plane] <= plane)
			{
				continue;
			}
			long const skip = node[-1];
			long const along_below = range->lower[op - _physlib_tree_command_split_x_plane];
			node += skip;
			if (along_below > plane)
			{
				continue;
			}
			physlib_tree_walk_bounds_cells(range, node - skip);
			continue;
		}
		// Two split planes come with separate offsets for both children.
		case _physlib_tree_command_split_x_16:
		case _physlib_tree_command_split_y_16:
		case _physlib_tree_command_split_z_16:
		{
			long const first_end = node[1];
			long const second_start = node[2];
			long const axis_lower = range->lower[op - _physlib_tree_command_split_x_16];
			long const first_skip = physlib_surface_tree_read_be16(node + 3);
			long const axis_upper = range->upper[op - _physlib_tree_command_split_x_16];
			node += 7;
			if (axis_upper <= second_start)
			{
				if (axis_lower >= first_end)
				{
					return;
				}
				node += first_skip;
				continue;
			}
			long const second_skip = physlib_surface_tree_read_be16(node - 2);
			node += second_skip;
			if (axis_lower >= first_end)
			{
				continue;
			}
			physlib_tree_walk_bounds_cells(range, node - second_skip + first_skip);
			continue;
		}
		// Reject the subtree if the range misses this slab in local cell coordinates.
		// A slab is the space between two parallel planes.
		case _physlib_tree_command_clip_x_8:
		case _physlib_tree_command_clip_y_8:
		case _physlib_tree_command_clip_z_8:
			if (range->upper[op - _physlib_tree_command_clip_x_8] < node[1])
			{
				return;
			}
			if (range->lower[op - _physlib_tree_command_clip_x_8] >= node[2])
			{
				return;
			}
			node += 3;
			continue;
		// These slab limits use 24-bit coordinates in the full grid.
		case _physlib_tree_command_clip_x_24:
		case _physlib_tree_command_clip_y_24:
		case _physlib_tree_command_clip_z_24:
			if (upper[op - _physlib_tree_command_clip_x_24] < physlib_surface_tree_read_be24(node + 1))
			{
				return;
			}
			if (lower[op - _physlib_tree_command_clip_x_24] > physlib_surface_tree_read_be24(node + 4))
			{
				return;
			}
			node += 7;
			continue;
		case _physlib_tree_command_jump_8:
			node += node[1] + 2;
			continue;
		case _physlib_tree_command_jump_16:
			node += physlib_surface_tree_read_be16(node + 1) + 3;
			continue;
		case _physlib_tree_command_jump_24:
			node += physlib_surface_tree_read_be24(node + 1) + 4;
			continue;
		case _physlib_tree_command_rescale_1:
		case _physlib_tree_command_rescale_2:
		case _physlib_tree_command_rescale_3:
		case _physlib_tree_command_rescale_4:
		{
			// Move to the encoded corner and recover one to four more bits from the full grid.
			long const step = op;
			copy.corner[0] = (node[1] + range->corner[0]) << step;
			copy.corner[1] = (node[2] + range->corner[1]) << step;
			copy.corner[2] = (node[3] + range->corner[2]) << step;
			copy.depth = range->depth + step;
			long const shift = k_physlib_grid_fraction_bits - copy.depth;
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
			range = (s_physlib_cell_range const *)&copy;
			node += 4;
			continue;
		}
		// Changes to the key base stay within this branch.
		case _physlib_tree_command_add_key_base_8:
		{
			long const delta = node[1];
			if (range != &copy)
			{
				copy = *range;
				range = (s_physlib_cell_range const *)&copy;
			}
			copy.key_base += delta;
			node += 2;
			continue;
		}
		case _physlib_tree_command_add_key_base_16:
		{
			long const delta = physlib_surface_tree_read_be16(node + 1);
			if (range != &copy)
			{
				copy = *range;
				range = (s_physlib_cell_range const *)&copy;
			}
			copy.key_base += delta;
			node += 3;
			continue;
		}
		case _physlib_tree_command_set_key_base_32:
		{
			long const start = physlib_surface_tree_read_be32(node + 1);
			if (range != &copy)
			{
				copy = *range;
				range = (s_physlib_cell_range const *)&copy;
			}
			copy.key_base = start;
			node += 5;
			continue;
		}

		// On the console, slots 1 through 3 write past the one-element array.
		// The PC version has room for all four. If the walk copies the parent's state
		// after this write, only slot zero is explicitly saved and restored.
		case _physlib_tree_command_set_value_8_slot_0:
		case _physlib_tree_command_set_value_8_slot_1:
		case _physlib_tree_command_set_value_8_slot_2:
		case _physlib_tree_command_set_value_8_slot_3:
		{
			long const byte = node[1];
			node += 2;
			copy.values[op - _physlib_tree_command_set_value_8_slot_0] = byte;
			break;
		}
		case _physlib_tree_command_set_value_16_slot_0:
		case _physlib_tree_command_set_value_16_slot_1:
		case _physlib_tree_command_set_value_16_slot_2:
		case _physlib_tree_command_set_value_16_slot_3:
			copy.values[op - _physlib_tree_command_set_value_16_slot_0] = physlib_surface_tree_read_be16(node + 1);
			node += 3;
			break;
		case _physlib_tree_command_set_value_32_slot_0:
		case _physlib_tree_command_set_value_32_slot_1:
		case _physlib_tree_command_set_value_32_slot_2:
		case _physlib_tree_command_set_value_32_slot_3:
			copy.values[op - _physlib_tree_command_set_value_32_slot_0] = physlib_surface_tree_read_be32(node + 1);
			node += 5;
			break;
		default:
			// An unknown command stops the game with a null write after the diagnostic.
			physlib_tree_get_output_streams()->first_stream()->physlib_text_stream_write_formatted("unknown command %i\n", op);
			((c_physlib_text_stream_flush_view *)physlib_tree_get_output_streams()->first_stream())->physlib_text_stream_flush_target();
			*(long *)0 = 0;
			return;
		case _physlib_tree_command_stop:
			return;
		case _physlib_tree_command_leaf_byte:
			offset = node[1];
			goto found;
		case _physlib_tree_command_leaf_word:
			offset = physlib_surface_tree_read_be16(node + 1);
			goto found;
		case _physlib_tree_command_leaf_tribyte:
			offset = physlib_surface_tree_read_be24(node + 1);
			goto found;
		case _physlib_tree_command_leaf_dword:
			offset = physlib_surface_tree_read_be32(node + 1);
			goto found;
		// Small leaf offsets fit in the command byte itself.
		case _physlib_tree_command_leaf_0:
		case _physlib_tree_command_leaf_1:
		case _physlib_tree_command_leaf_2:
		case _physlib_tree_command_leaf_3:
		case _physlib_tree_command_leaf_4:
		case _physlib_tree_command_leaf_5:
		case _physlib_tree_command_leaf_6:
		case _physlib_tree_command_leaf_7:
		case _physlib_tree_command_leaf_8:
		case _physlib_tree_command_leaf_9:
		case _physlib_tree_command_leaf_10:
		case _physlib_tree_command_leaf_11:
		case _physlib_tree_command_leaf_12:
		case _physlib_tree_command_leaf_13:
		case _physlib_tree_command_leaf_14:
		case _physlib_tree_command_leaf_15:
		case _physlib_tree_command_leaf_16:
		case _physlib_tree_command_leaf_17:
		case _physlib_tree_command_leaf_18:
		case _physlib_tree_command_leaf_19:
		case _physlib_tree_command_leaf_20:
		case _physlib_tree_command_leaf_21:
		case _physlib_tree_command_leaf_22:
		case _physlib_tree_command_leaf_23:
		case _physlib_tree_command_leaf_24:
		case _physlib_tree_command_leaf_25:
		case _physlib_tree_command_leaf_26:
		case _physlib_tree_command_leaf_27:
		case _physlib_tree_command_leaf_28:
		case _physlib_tree_command_leaf_29:
		case _physlib_tree_command_leaf_30:
		case _physlib_tree_command_leaf_31:
			offset = op - _physlib_tree_command_leaf_0;
			goto found;
		}
		// A parent copy would overwrite slot zero along with the rest of the state.
		value = copy.values[0];
		if (range != &copy)
		{
			copy = *range;
			range = (s_physlib_cell_range const *)&copy;
		}
		copy.values[0] = value;
	}
found:
	((s_physlib_surface_key_list *)keys)->append(range->key_base + offset);
}

// Appends candidate keys for a box in another frame. The matrix takes the box to the tree's frame.
// Projecting the half extents onto the tree's axes gives an axis-aligned box, expanded by the tolerance
// on each side.
// @retail 0x2fff90
void c_physlib_tree_box_query::physlib_tree_query_transformed_box(void const *tree_, const c_query_transform *matrix, const __m128 *half_extents, float tolerance, s_surface_key_array *keys_)
{
	keys = keys_;
	tree = (s_physlib_surface_tree const *)tree_;
	__m128 const extents = *half_extents;
	__m128 const magnitude_mask = *(__m128 const *)g_physlib_vector_absolute_value_mask;
	__m128 const x = _mm_and_ps(_mm_mul_ps(_mm_shuffle_ps(extents, extents, k_shuffle_splat_x), matrix->axes[0]), magnitude_mask);
	__m128 const y = _mm_and_ps(_mm_mul_ps(_mm_shuffle_ps(extents, extents, k_shuffle_splat_y), matrix->axes[1]), magnitude_mask);
	__m128 const z = _mm_and_ps(_mm_mul_ps(_mm_shuffle_ps(extents, extents, k_shuffle_splat_z), matrix->axes[2]), magnitude_mask);
	__m128 const tolerances = _mm_set1_ps(tolerance);
	s_query_bounds bounds;
	bounds.maximum = _mm_add_ps(_mm_add_ps(_mm_add_ps(x, y), z), tolerances);
	bounds.minimum = _mm_xor_ps(bounds.maximum, *(__m128 const *)g_physlib_vector_sign_mask);
	bounds.maximum = _mm_add_ps(bounds.maximum, matrix->position);
	bounds.minimum = _mm_add_ps(bounds.minimum, matrix->position);

	// Subtracting one full grid unit from both rounded ends shifts the box without changing its size.
	float const *minimum = bounds.minimum.m128_f32;
	float const *maximum = bounds.maximum.m128_f32;
	lower[0] = physlib_tree_round_bounds_coordinate((minimum[0] - tree->origin[0]) * tree->scale) - 1;
	upper[0] = physlib_tree_round_bounds_coordinate((maximum[0] - tree->origin[0]) * tree->scale) - 1;
	lower[1] = physlib_tree_round_bounds_coordinate((minimum[1] - tree->origin[1]) * tree->scale) - 1;
	upper[1] = physlib_tree_round_bounds_coordinate((maximum[1] - tree->origin[1]) * tree->scale) - 1;
	lower[2] = physlib_tree_round_bounds_coordinate((minimum[2] - tree->origin[2]) * tree->scale) - 1;
	upper[2] = physlib_tree_round_bounds_coordinate((maximum[2] - tree->origin[2]) * tree->scale) - 1;

	// The walk starts with whole steps of the root cell, counted from the root corner.
	s_physlib_cell_range range;
	range.lower[0] = lower[0] >> k_physlib_grid_fraction_bits;
	range.upper[0] = (upper[0] >> k_physlib_grid_fraction_bits) + 1;
	range.lower[1] = lower[1] >> k_physlib_grid_fraction_bits;
	range.upper[1] = (upper[1] >> k_physlib_grid_fraction_bits) + 1;
	range.lower[2] = lower[2] >> k_physlib_grid_fraction_bits;
	range.upper[2] = (upper[2] >> k_physlib_grid_fraction_bits) + 1;
	range.corner[0] = 0;
	range.corner[1] = 0;
	range.corner[2] = 0;
	range.key_base = 0;
	range.depth = 0;
	range.values[0] = 0;
	// Using the original argument avoids reloading the tree pointer from the query.
	physlib_tree_walk_bounds_cells(&range, ((s_physlib_surface_tree const *)tree_)->nodes);
}

// Appends candidate keys for an axis-aligned box. Both corners become grid coordinates.
// The root range drops 16 fractional bits and extends the upper limit by one step on each axis.
// @retail 0x300150
void c_physlib_tree_bounds_query::physlib_tree_query_bounds(void const *tree_, const s_query_bounds *bounds, s_surface_key_array *keys_)
{
	keys = keys_;
	tree = (s_physlib_surface_tree const *)tree_;

	// Subtracting one full grid unit from both rounded ends shifts the box without changing its size.
	float const *minimum = bounds->minimum.m128_f32;
	float const *maximum = bounds->maximum.m128_f32;
	lower[0] = physlib_tree_round_bounds_coordinate((minimum[0] - tree->origin[0]) * tree->scale) - 1;
	upper[0] = physlib_tree_round_bounds_coordinate((maximum[0] - tree->origin[0]) * tree->scale) - 1;
	lower[1] = physlib_tree_round_bounds_coordinate((minimum[1] - tree->origin[1]) * tree->scale) - 1;
	upper[1] = physlib_tree_round_bounds_coordinate((maximum[1] - tree->origin[1]) * tree->scale) - 1;
	lower[2] = physlib_tree_round_bounds_coordinate((minimum[2] - tree->origin[2]) * tree->scale) - 1;
	upper[2] = physlib_tree_round_bounds_coordinate((maximum[2] - tree->origin[2]) * tree->scale) - 1;

	// The walk starts with whole steps of the root cell, counted from the root corner.
	s_physlib_cell_range range;
	range.lower[0] = lower[0] >> k_physlib_grid_fraction_bits;
	range.upper[0] = (upper[0] >> k_physlib_grid_fraction_bits) + 1;
	range.lower[1] = lower[1] >> k_physlib_grid_fraction_bits;
	range.upper[1] = (upper[1] >> k_physlib_grid_fraction_bits) + 1;
	range.lower[2] = lower[2] >> k_physlib_grid_fraction_bits;
	range.upper[2] = (upper[2] >> k_physlib_grid_fraction_bits) + 1;
	range.corner[0] = 0;
	range.corner[1] = 0;
	range.corner[2] = 0;
	range.key_base = 0;
	range.depth = 0;
	range.values[0] = 0;
	// Using the original argument avoids reloading the tree pointer from the query.
	physlib_tree_walk_bounds_cells(&range, ((s_physlib_surface_tree const *)tree_)->nodes);
}

// The state of the sphere walk on one branch. The center counts steps of the current precision from
// the current corner, and the radius uses the same steps. A cell spans 255 of them along an axis.
// The shift counts the grid bits discarded at this level. Leaf offsets are relative to the current
// key base. The walk carries values down the branch, but no query here uses them.
struct s_physlib_sphere_walk
{
	long centre[k_physlib_grid_axis_count];
	long radius;
	long corner[k_physlib_grid_axis_count];
	long key_base;
	long shift;
	long values[PHYSLIB_TREE_VALUE_SLOTS];
};

// Converts a sphere coordinate or radius to an integer in the same way as physlib_tree_round_bounds_coordinate.
__forceinline int physlib_tree_round_sphere_value(float value)
{
	int result;
	__asm
	{
		fld value
		fistp result
	}
	return result;
}

// The state of a sphere query. Each rescale command derives the coarser center and radius in
// s_physlib_sphere_walk from the ones here.
class c_physlib_tree_sphere_query
{
public:
	s_surface_key_array *keys;
	long before_grid_centre[3]; // Nothing here uses these words.
	// These coordinates and the radius retain the full precision of the fixed-point grid.
	long centre[k_physlib_grid_axis_count];
	long radius;

	void physlib_tree_query_sphere(void const *tree, const __m128 *sphere, s_surface_key_array *keys);
	void physlib_tree_walk_sphere_cells(s_physlib_sphere_walk const *sphere_state, unsigned char const *node);
};

// Appends candidate child keys for the sphere. The walk tests the sphere against split
// planes and slabs in each cell.
// At each finer level the walk recomputes the center and radius from the full grid.
// @retail 0x300290
void c_physlib_tree_sphere_query::physlib_tree_walk_sphere_cells(s_physlib_sphere_walk const *sphere_state, unsigned char const *node)
{
	s_physlib_sphere_walk copy;
	long offset;
	long value;
	long position;
	long extent;
	long first_maximum;
	long second_minimum;
	// Cases that continue the walk move node past the command and its operands, as in the box walk.
	for (;;)
	{
		unsigned char const code = *node;
		long const op = code;
		switch (op)
		{
		// The center lies at position along the sum or difference that the command splits, and the test
		// covers extent to either side of it. The first child ends at first_maximum and the second begins
		// at second_minimum.
		// Add half the radius, rounded down, and one step for the diagonal test. Along a sum or difference
		// of two coordinates a sphere reaches the square root of two (about 1.41) times its radius.
		// Each subtracted coordinate adds 255 to the projected center, equivalent to subtracting
		// 255 from both split limits.
		case _physlib_tree_command_split_y_plus_z:
			first_maximum = node[1] * 2;
			second_minimum = node[2] * 2;
			position = sphere_state->centre[1] + sphere_state->centre[2];
			extent = sphere_state->radius + (sphere_state->radius >> 1) + 1;
			goto split;
		case _physlib_tree_command_split_y_minus_z:
			first_maximum = node[1] * 2;
			second_minimum = node[2] * 2;
			position = sphere_state->centre[1] - sphere_state->centre[2] + k_physlib_grid_cell_span;
			extent = sphere_state->radius + (sphere_state->radius >> 1) + 1;
			goto split;
		case _physlib_tree_command_split_x_plus_z:
			first_maximum = node[1] * 2;
			second_minimum = node[2] * 2;
			position = sphere_state->centre[0] + sphere_state->centre[2];
			extent = sphere_state->radius + (sphere_state->radius >> 1) + 1;
			goto split;
		case _physlib_tree_command_split_x_minus_z:
			first_maximum = node[1] * 2;
			second_minimum = node[2] * 2;
			position = sphere_state->centre[0] - sphere_state->centre[2] + k_physlib_grid_cell_span;
			extent = sphere_state->radius + (sphere_state->radius >> 1) + 1;
			goto split;
		case _physlib_tree_command_split_x_plus_y:
			first_maximum = node[1] * 2;
			second_minimum = node[2] * 2;
			position = sphere_state->centre[0] + sphere_state->centre[1];
			extent = sphere_state->radius + (sphere_state->radius >> 1) + 1;
			goto split;
		case _physlib_tree_command_split_x_minus_y:
			first_maximum = node[1] * 2;
			second_minimum = node[2] * 2;
			position = sphere_state->centre[0] - sphere_state->centre[1] + k_physlib_grid_cell_span;
			extent = sphere_state->radius + (sphere_state->radius >> 1) + 1;
			goto split;
		// Diagonals across all three axes use four times the radius. The sphere reaches only the
		// square root of three (about 1.73) times its radius there, so the walk can also visit a
		// child that the sphere misses.
		case _physlib_tree_command_split_x_plus_y_plus_z:
			first_maximum = node[1] * 3;
			second_minimum = node[2] * 3;
			position = sphere_state->centre[2] + sphere_state->centre[1] + sphere_state->centre[0];
			extent = sphere_state->radius * k_physlib_grid_diagonal_radius_scale;
			goto split;
		case _physlib_tree_command_split_x_plus_y_minus_z:
			first_maximum = node[1] * 3;
			second_minimum = node[2] * 3;
			position = sphere_state->centre[1] - sphere_state->centre[2] + sphere_state->centre[0] + k_physlib_grid_cell_span;
			extent = sphere_state->radius * k_physlib_grid_diagonal_radius_scale;
			goto split;
		case _physlib_tree_command_split_x_minus_y_plus_z:
			first_maximum = node[1] * 3;
			second_minimum = node[2] * 3;
			position = sphere_state->centre[2] - sphere_state->centre[1] + sphere_state->centre[0] + k_physlib_grid_cell_span;
			extent = sphere_state->radius * k_physlib_grid_diagonal_radius_scale;
			goto split;
		case _physlib_tree_command_split_x_minus_y_minus_z:
			first_maximum = node[1] * 3;
			second_minimum = node[2] * 3;
			position = sphere_state->centre[0] - sphere_state->centre[2] - sphere_state->centre[1] + 2 * k_physlib_grid_cell_span;
			extent = sphere_state->radius * k_physlib_grid_diagonal_radius_scale;
			goto split;

		case _physlib_tree_command_split_x:
		case _physlib_tree_command_split_y:
		case _physlib_tree_command_split_z:
			first_maximum = node[1];
			second_minimum = node[2];
			position = sphere_state->centre[op - _physlib_tree_command_split_x];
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
			physlib_tree_walk_sphere_cells(sphere_state, node - skip);
			continue;
		}

		// A single split plane gives an offset only for the second child.
		case _physlib_tree_command_split_x_plane:
		case _physlib_tree_command_split_y_plane:
		case _physlib_tree_command_split_z_plane:
		{
			long const plane = node[1];
			long const reach = sphere_state->radius;
			position = sphere_state->centre[op - _physlib_tree_command_split_x_plane];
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
			physlib_tree_walk_sphere_cells(sphere_state, node - skip);
			continue;
		}
		// Two split planes come with separate offsets for both children.
		case _physlib_tree_command_split_x_16:
		case _physlib_tree_command_split_y_16:
		case _physlib_tree_command_split_z_16:
		{
			long const first_end = node[1];
			long const second_start = node[2];
			long const along = sphere_state->centre[op - _physlib_tree_command_split_x_16];
			long const reach = sphere_state->radius;
			long const first_skip = physlib_surface_tree_read_be16(node + 3);
			node += 7;
			if (along + reach < second_start)
			{
				node += first_skip;
				continue;
			}
			long const second_skip = physlib_surface_tree_read_be16(node - 2);
			node += second_skip;
			if (along > reach + first_end)
			{
				continue;
			}
			physlib_tree_walk_sphere_cells(sphere_state, node - second_skip + first_skip);
			continue;
		}
		// Reject the subtree if the sphere misses the slab in local cell coordinates.
		case _physlib_tree_command_clip_x_8:
		case _physlib_tree_command_clip_y_8:
		case _physlib_tree_command_clip_z_8:
		{
			long const along = sphere_state->centre[op - _physlib_tree_command_clip_x_8];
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
		case _physlib_tree_command_clip_x_24:
		case _physlib_tree_command_clip_y_24:
		case _physlib_tree_command_clip_z_24:
		{
			long const along = centre[op - _physlib_tree_command_clip_x_24];
			long const reach = radius;
			unsigned char const *const first = node + 1;
			if (reach + along < physlib_surface_tree_read_be24(first))
			{
				return;
			}
			if (along > physlib_surface_tree_read_be24(node + 4) + reach)
			{
				return;
			}
			node += 7;
			continue;
		}
		case _physlib_tree_command_jump_8:
			node += node[1] + 2;
			continue;
		case _physlib_tree_command_jump_16:
			node += physlib_surface_tree_read_be16(node + 1) + 3;
			continue;
		case _physlib_tree_command_jump_24:
			node += physlib_surface_tree_read_be24(node + 1) + 4;
			continue;
		// The finer grid allows one extra step for the radius.
		case _physlib_tree_command_rescale_1:
		case _physlib_tree_command_rescale_2:
		case _physlib_tree_command_rescale_3:
		case _physlib_tree_command_rescale_4:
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
		// Changes to the key base stay within this branch.
		case _physlib_tree_command_add_key_base_8:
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
		case _physlib_tree_command_add_key_base_16:
		{
			long const delta = physlib_surface_tree_read_be16(node + 1);
			if (sphere_state != &copy)
			{
				copy = *sphere_state;
				sphere_state = &copy;
			}
			copy.key_base += delta;
			node += 3;
			continue;
		}
		case _physlib_tree_command_set_key_base_32:
		{
			long const start = physlib_surface_tree_read_be32(node + 1);
			if (sphere_state != &copy)
			{
				copy = *sphere_state;
				sphere_state = &copy;
			}
			copy.key_base = start;
			node += 5;
			continue;
		}

		// On the console, slots 1 through 3 write past the one-element array.
		// The PC version has room for all four. If the walk copies the parent's state
		// after this write, only slot zero is explicitly saved and restored.
		case _physlib_tree_command_set_value_8_slot_0:
		case _physlib_tree_command_set_value_8_slot_1:
		case _physlib_tree_command_set_value_8_slot_2:
		case _physlib_tree_command_set_value_8_slot_3:
		{
			long const byte = node[1];
			node += 2;
			copy.values[op - _physlib_tree_command_set_value_8_slot_0] = byte;
			break;
		}
		case _physlib_tree_command_set_value_16_slot_0:
		case _physlib_tree_command_set_value_16_slot_1:
		case _physlib_tree_command_set_value_16_slot_2:
		case _physlib_tree_command_set_value_16_slot_3:
			copy.values[op - _physlib_tree_command_set_value_16_slot_0] = physlib_surface_tree_read_be16(node + 1);
			node += 3;
			break;
		case _physlib_tree_command_set_value_32_slot_0:
		case _physlib_tree_command_set_value_32_slot_1:
		case _physlib_tree_command_set_value_32_slot_2:
		case _physlib_tree_command_set_value_32_slot_3:
			copy.values[op - _physlib_tree_command_set_value_32_slot_0] = physlib_surface_tree_read_be32(node + 1);
			node += 5;
			break;
		default:
			// An unknown command stops the game with a null write after the diagnostic.
			physlib_tree_get_output_streams()->first_stream()->physlib_text_stream_write_formatted("unknown command %i\n", op);
			((c_physlib_text_stream_flush_view *)physlib_tree_get_output_streams()->first_stream())->physlib_text_stream_flush_target();
			*(long *)0 = 0;
			return;
		case _physlib_tree_command_stop:
			return;
		case _physlib_tree_command_leaf_byte:
			offset = node[1];
			goto found;
		case _physlib_tree_command_leaf_word:
			offset = physlib_surface_tree_read_be16(node + 1);
			goto found;
		case _physlib_tree_command_leaf_tribyte:
			offset = physlib_surface_tree_read_be24(node + 1);
			goto found;
		case _physlib_tree_command_leaf_dword:
			offset = physlib_surface_tree_read_be32(node + 1);
			goto found;
		// Small leaf offsets fit in the command byte itself.
		case _physlib_tree_command_leaf_0:
		case _physlib_tree_command_leaf_1:
		case _physlib_tree_command_leaf_2:
		case _physlib_tree_command_leaf_3:
		case _physlib_tree_command_leaf_4:
		case _physlib_tree_command_leaf_5:
		case _physlib_tree_command_leaf_6:
		case _physlib_tree_command_leaf_7:
		case _physlib_tree_command_leaf_8:
		case _physlib_tree_command_leaf_9:
		case _physlib_tree_command_leaf_10:
		case _physlib_tree_command_leaf_11:
		case _physlib_tree_command_leaf_12:
		case _physlib_tree_command_leaf_13:
		case _physlib_tree_command_leaf_14:
		case _physlib_tree_command_leaf_15:
		case _physlib_tree_command_leaf_16:
		case _physlib_tree_command_leaf_17:
		case _physlib_tree_command_leaf_18:
		case _physlib_tree_command_leaf_19:
		case _physlib_tree_command_leaf_20:
		case _physlib_tree_command_leaf_21:
		case _physlib_tree_command_leaf_22:
		case _physlib_tree_command_leaf_23:
		case _physlib_tree_command_leaf_24:
		case _physlib_tree_command_leaf_25:
		case _physlib_tree_command_leaf_26:
		case _physlib_tree_command_leaf_27:
		case _physlib_tree_command_leaf_28:
		case _physlib_tree_command_leaf_29:
		case _physlib_tree_command_leaf_30:
		case _physlib_tree_command_leaf_31:
			offset = op - _physlib_tree_command_leaf_0;
			goto found;
		}
		// A parent copy would overwrite slot zero along with the rest of the state.
		value = copy.values[0];
		if (sphere_state != &copy)
		{
			copy = *sphere_state;
			sphere_state = &copy;
		}
		copy.values[0] = value;
	}
found:
	((s_physlib_surface_key_list *)keys)->append(sphere_state->key_base + offset);
}

// Appends candidate keys for a sphere. The first three components give the center
// and the fourth gives the radius. The root search allows one extra step for the radius.
// @retail 0x3008d0
void c_physlib_tree_sphere_query::physlib_tree_query_sphere(void const *tree_, const __m128 *sphere, s_surface_key_array *keys_)
{
	s_physlib_surface_tree const *tree = (s_physlib_surface_tree const *)tree_;
	unsigned char const *const &nodes = tree->nodes;
	keys = keys_;
	// The center and radius share a vector but only the center needs the origin offset.
	float const *sphere_components = sphere->m128_f32;
	centre[0] = physlib_tree_round_sphere_value((sphere_components[0] - tree->origin[0]) * tree->scale) - 1;
	centre[1] = physlib_tree_round_sphere_value((sphere_components[1] - tree->origin[1]) * tree->scale) - 1;
	centre[2] = physlib_tree_round_sphere_value((sphere_components[2] - tree->origin[2]) * tree->scale) - 1;
	radius = physlib_tree_round_sphere_value(sphere_components[k_physlib_sphere_radius_lane] * tree->scale);

	// The root has no corner offset and discards all fractional bits.
	s_physlib_sphere_walk sphere_state;
	sphere_state.centre[0] = centre[0] >> k_physlib_grid_fraction_bits;
	sphere_state.centre[1] = centre[1] >> k_physlib_grid_fraction_bits;
	sphere_state.centre[2] = centre[2] >> k_physlib_grid_fraction_bits;
	sphere_state.radius = (radius >> k_physlib_grid_fraction_bits) + 1;
	sphere_state.corner[0] = 0;
	sphere_state.corner[1] = 0;
	sphere_state.corner[2] = 0;
	sphere_state.key_base = 0;
	sphere_state.values[0] = 0;
	sphere_state.shift = k_physlib_grid_fraction_bits;
	physlib_tree_walk_sphere_cells(&sphere_state, nodes);
}

// Increments the tree's reference count when a shape acquires the shared tree.
// @retail 0x3009b0
void c_physlib_counted_tree::physlib_tree_add_reference()
{
	reference_count++;
}
