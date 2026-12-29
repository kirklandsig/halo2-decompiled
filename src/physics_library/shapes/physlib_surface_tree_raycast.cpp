// @flags /O2 /GL-
// Casts a ray through a surface tree to find the child shapes of a collection that it can hit.
// The tree is a stream of byte commands that split space into smaller and smaller cells
// (physlib_tree_commands.h). A leaf of the tree gives an offset. With the key base of its branch
// it makes the key of one child shape, which the code calls a leaf as well.
//
// The two casts at the end of the file are the place to begin. physlib_tree_cast_ray asks for a single hit
// and keeps the last one reported. That is the closest only if every shape rejects hits beyond the cutoff,
// the fraction of the ray where the search ends. physlib_tree_collect_ray_hits passes hits to a callback,
// which can lower the cutoff.
//
// Both call physlib_tree_walk_ray_cells, which follows the commands and skips branches out of reach.
// At the label reached, a filter can reject the key. Otherwise the collection supplies the shape.
// Box and sphere queries (physlib_surface_tree_queries.cpp) round their input to fixed-point coordinates with
// 16 fractional bits. The ray stays in floating point on the same grid.

#include "physlib_tree_commands.h"
#include <xmmintrin.h>
#include "physlib_shuffle_orders.h"
#include "physlib_tree_shape.h"
#include "physlib_collidable_body.h"
#include "physlib_contact_queries.h"
#include "physlib_text_stream.h"
#include "physlib_output_streams.h"
#include "port_differences.h"

// The tree's scale counts units of its full grid of 24-bit coordinates. One step of the root cell has this many.
// Box and sphere queries drop these 16 bits at the root. The ray keeps them as the fraction of a step.
#define k_physlib_grid_units_per_root_step 65536.0f

// Interpolation subtracts the fraction from one in all four lanes at once.
static __declspec(align(16)) const float g_physlib_interpolation_ones[4] = {1.0f, 1.0f, 1.0f, 1.0f};

// The tree as ray casts read it. Origin and scale of c_physlib_counted_tree form a single vector,
// and the commands start at nodes.
struct s_physlib_raycast_tree
{
	enum { k_physlib_grid_scale_lane = 3 };
	__m128 origin_and_scale;
	char before_reference_count[0x24 - 0x10]; // Includes the tree size at 0x20 in c_physlib_counted_tree.
	long reference_count;
	char before_nodes[0x30 - 0x28];
	char nodes[1];
};

// The answer of the filter (true if it accepts the child) or of a single-hit test (true for a hit).
// Both return it by value.
struct s_physlib_ray_test_result
{
	s_physlib_ray_test_result() {}

	bool value;
};

// Decides by its key whether the ray tests a child of the collection. The child's shape need not exist yet.
class c_physlib_ray_leaf_filter
{
public:
	virtual s_physlib_ray_test_result accepts(s_physlib_filtered_ray const *ray, void const *collection, long key) = 0;
};

// A cutoff as a float and as its bits. It runs from zero at the start of the original ray to one at its end.
// The walk copies the callback's cutoff as a whole word, as the original does.
union s_physlib_ray_fraction
{
	float fraction;
	long bits;
};

// The hit that physlib_tree_cast_ray leaves for its caller. A later hit replaces it, even one that lies farther
// if the shape ignores the cutoff. s_physlib_collection_ray_hit in physlib_shape_collection.h is the same record.
struct s_physlib_single_ray_hit
{
	float normal[4];
	long key;
	long fraction_bits; // The bits of a float. The caller sets the first limit here.
};

CHECK_OFFSET(c_query_callback, fraction, 4);
CHECK_SIZE(s_physlib_ray_fraction, sizeof(long));
CHECK_OFFSET(s_physlib_single_ray_hit, key, 0x10);
CHECK_OFFSET(s_physlib_single_ray_hit, fraction_bits, 0x14);

// The child shape at a leaf of the tree. The unused entries preserve the virtual method order
// in physlib_shape_collection.h.
// cast_ray tests the ray for a single hit and returns true if it writes one.
// collect_hit passes hits to the callback. The marker of a geometry instance reports itself
// without a test of the ray (collision_instance_markers.cpp) and leaves that test to the callback.
class c_physlib_raycast_leaf
{
public:
	virtual void unused_destructor_slot() {}
	virtual void unused_copy_name_slot() {}
	virtual void unused_set_name_slot() {}
	virtual void unused_get_type_descriptor_slot() {}
	virtual void unused_add_referenced_object_slot() {}
	virtual void unused_shape_kind_slot() {}
	virtual void unused_get_bounds_slot() {}
	virtual void unused_reach_slot() {}
	virtual s_physlib_ray_test_result cast_ray(s_physlib_filtered_ray const *ray,
		s_physlib_single_ray_hit *hit_output) = 0;
	virtual void collect_hit(s_physlib_filtered_ray const *ray, void const *context, c_query_callback *callback) = 0;
};

// The collection looks up a leaf by key and can construct it in the supplied buffer.
// leaf_at_key is make_shape of c_physlib_shape_collection (physlib_shape_collection.h), declared here without const.
class c_physlib_raycast_collection
{
public:
	virtual void unused_destructor_slot() {}
	virtual void unused_copy_name_slot() {}
	virtual void unused_set_name_slot() {}
	virtual void unused_get_type_descriptor_slot() {}
	virtual void unused_add_referenced_object_slot() {}
	virtual void unused_shape_kind_slot() {}
	virtual void unused_get_bounds_slot() {}
	virtual void unused_reach_slot() {}
	virtual void unused_cast_ray_slot() {}
	virtual void unused_collect_hit_slot() {}
	virtual void unused_child_count_slot() {}
	virtual void unused_first_key_slot() {}
	virtual void unused_next_key_slot() {}
	virtual c_physlib_raycast_leaf *leaf_at_key(long key, void *buffer) = 0;
};

// Tells the callback which leaf it hears from: the shape, its key and the parent whose placement it shares.
// The callback reads these words as s_node (query_node.h). Only collect_hit receives them.
struct s_physlib_ray_leaf_context
{
	c_physlib_raycast_leaf *leaf;
	long key;
	long placement; // Address of the parent's placement.
	s_physlib_ray_body *parent;
};
CHECK_OFFSET(s_physlib_collidable_body, placement, 8);

// Copies one scale or interpolation factor to all four lanes.
__forceinline __m128 physlib_tree_ray_walk_splat(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, k_shuffle_splat_x);
}

// A point or an offset on the grid. Components 0 to 2 are x, y and z, and no test reads the fourth.
// Subtraction and scaling update all four components in place.
struct s_physlib_ray_vector
{
	__m128 value;

	void operator=(s_physlib_ray_vector const &other)
	{
		value = other.value;
	}

	float &operator()(int i)
	{
		return value.m128_f32[i];
	}

	float operator()(int i) const
	{
		return value.m128_f32[i];
	}

	void subtract(s_physlib_ray_vector const &other)
	{
		value = _mm_sub_ps(value, other.value);
	}

	void scale(float factor)
	{
		value = _mm_mul_ps(physlib_tree_ray_walk_splat(factor), value);
	}
};

// The cell that a branch of the tree has reached, and what its commands have set so far.
// A point has the cell coordinates (point - tree origin) * scale - offset.
struct s_physlib_ray_walk_state
{
	s_physlib_ray_vector offset;
	long precision_bits_gained; // Sum of the rescale shifts since the root. No geometric test uses it.
	float scale;
	long key_base; // Each leaf below adds its offset to this.
	long values[PHYSLIB_TREE_VALUE_SLOTS]; // A rescale copies only slot zero explicitly. Leaves use none of the values.
};

// Indices of the two ends of a segment.
enum { _ray_from = 0, _ray_to = 1 };

// The part of the ray that the walk still has to follow, in the coordinates of the current cell.
struct s_physlib_grid_ray
{
	s_physlib_ray_vector endpoint[2];
};

// The command stream stores multibyte operands in big-endian order.
#define PHYSLIB_SURFACE_RAY_READ_TWO_BYTES(p) (((p)[0] << 8) + (p)[1])
#define PHYSLIB_SURFACE_RAY_READ_THREE_BYTES(p) (((((p)[0] << 8) + (p)[1]) << 8) + (p)[2])
#define PHYSLIB_SURFACE_RAY_READ_FOUR_BYTES(p) (((((((p)[0] << 8) + (p)[1]) << 8) + (p)[2]) << 8) + (p)[3])

// Returns the upper clip limit from three bytes. The lower limit uses a macro for the same
// calculation to match the original's code.
__forceinline long physlib_tree_ray_read_be24(unsigned char const *p)
{
	long const high = p[0];
	long const middle = p[1];
	long const low = p[2];
	return (high << 16) + (middle << 8) + low;
}

// Returns a writable copy of the branch state. The walk shares the caller's state until the first change.
__forceinline s_physlib_ray_walk_state *physlib_ray_get_writable_state(s_physlib_ray_walk_state *&state, s_physlib_ray_walk_state &copy)
{
	if (state != &copy)
	{
		copy = *state;
		state = &copy;
	}
	return &copy;
}

// Returns the point at the given fraction of the segment, interpolating all four lanes together.
__forceinline __m128 physlib_tree_ray_lerp(__m128 from, __m128 to, float fraction)
{
	__m128 const t = physlib_tree_ray_walk_splat(fraction);
	return _mm_add_ps(_mm_mul_ps(_mm_sub_ps(*(__m128 const *)g_physlib_interpolation_ones, t), from),
		_mm_mul_ps(t, to));
}

// Follows the commands of one branch with the segment of the ray that lies in it, and tests the ray against
// the shape of the leaf where the branch ends.
// If the segment reaches only one child of a split, the loop continues in that child. If it reaches both,
// the walk calls itself for the near child, the one that comes first along the ray, with a copy of the segment
// clipped to that child. A cutoff below one sets the far segment's end from the original ray.
// An axis split can then skip the far child. Otherwise the loop continues in that child.
// The walk changes segment in place. Shapes receive the original ray.
// With hit_output, a shape that is hit writes its hit there and so sets the cutoff. Without it, the shape
// gets the callback, with its key and parent in s_physlib_ray_leaf_context, and the callback holds the cutoff.
// @retail 0x3009e0
void c_physlib_tree_ray_cast::physlib_tree_walk_ray_cells(s_physlib_ray_walk_state *state, void const *branch_commands, s_physlib_grid_ray *const segment)
{
	unsigned char const *commands = (unsigned char const *)branch_commands;
	s_physlib_ray_walk_state copy; // This branch's own state, once a command has changed it.
	s_physlib_grid_ray near_segment;
	// Distances in bytes from the end of a split command to the commands of its two children.
	long first_offset;
	long second_offset;
	long axis;
	long key;
	long value;
	// Where the first child ends and the second starts along the split direction. The children can overlap.
	float first_end;
	float second_start;
	// Endpoints projected onto the current split direction or clipping axis.
	float projected_from;
	float projected_to;
	float low;
	float high;

	// Each split projects both ends onto its axis or diagonal before the shared test at split.
	for (;;)
	{
		// The command as a byte and, for the switch, as a long.
		unsigned char const code = *commands;
		long const op = code;
		// Diagonal splits leave axis out of range so the cutoff test skips the single-axis comparison.
		axis = _physlib_grid_axis_none;
		switch (op)
		{
		// A diagonal limit is the byte times the number of coordinates, less 255 for each one subtracted.
		case _physlib_tree_command_split_y_plus_z:
			first_end = (float)(commands[1] * 2);
			second_start = (float)(commands[2] * 2);
			projected_from = segment->endpoint[_ray_from](2) + segment->endpoint[_ray_from](1);
			projected_to = segment->endpoint[_ray_to](2) + segment->endpoint[_ray_to](1);
			goto split_4;
		case _physlib_tree_command_split_y_minus_z:
			first_end = (float)(commands[1] * 2 - k_physlib_grid_cell_span);
			second_start = (float)(commands[2] * 2 - k_physlib_grid_cell_span);
			projected_from = segment->endpoint[_ray_from](1) - segment->endpoint[_ray_from](2);
			projected_to = segment->endpoint[_ray_to](1) - segment->endpoint[_ray_to](2);
			goto split_4;
		case _physlib_tree_command_split_x_plus_z:
			first_end = (float)(commands[1] * 2);
			second_start = (float)(commands[2] * 2);
			projected_from = segment->endpoint[_ray_from](2) + segment->endpoint[_ray_from](0);
			projected_to = segment->endpoint[_ray_to](2) + segment->endpoint[_ray_to](0);
			goto split_4;
		case _physlib_tree_command_split_x_minus_z:
			first_end = (float)(commands[1] * 2 - k_physlib_grid_cell_span);
			second_start = (float)(commands[2] * 2 - k_physlib_grid_cell_span);
			projected_from = segment->endpoint[_ray_from](0) - segment->endpoint[_ray_from](2);
			projected_to = segment->endpoint[_ray_to](0) - segment->endpoint[_ray_to](2);
			goto split_4;
		case _physlib_tree_command_split_x_plus_y:
			first_end = (float)(commands[1] * 2);
			second_start = (float)(commands[2] * 2);
			projected_from = segment->endpoint[_ray_from](1) + segment->endpoint[_ray_from](0);
			projected_to = segment->endpoint[_ray_to](1) + segment->endpoint[_ray_to](0);
			goto split_4;
		case _physlib_tree_command_split_x_minus_y:
			first_end = (float)(commands[1] * 2 - k_physlib_grid_cell_span);
			second_start = (float)(commands[2] * 2 - k_physlib_grid_cell_span);
			projected_from = segment->endpoint[_ray_from](0) - segment->endpoint[_ray_from](1);
			projected_to = segment->endpoint[_ray_to](0) - segment->endpoint[_ray_to](1);
			goto split_4;
		// These splits project onto diagonals between opposite cell corners.
		case _physlib_tree_command_split_x_plus_y_plus_z:
			first_end = (float)(commands[1] * 3);
			second_start = (float)(commands[2] * 3);
			projected_from = segment->endpoint[_ray_from](2) + segment->endpoint[_ray_from](1) + segment->endpoint[_ray_from](0);
			projected_to = segment->endpoint[_ray_to](2) + segment->endpoint[_ray_to](1) + segment->endpoint[_ray_to](0);
			goto split_4;
		case _physlib_tree_command_split_x_plus_y_minus_z:
			first_end = (float)((commands[1] - k_physlib_grid_third_cell_span) * 3);
			second_start = (float)((commands[2] - k_physlib_grid_third_cell_span) * 3);
			projected_from = segment->endpoint[_ray_from](1) + segment->endpoint[_ray_from](0) - segment->endpoint[_ray_from](2);
			projected_to = segment->endpoint[_ray_to](1) + segment->endpoint[_ray_to](0) - segment->endpoint[_ray_to](2);
			goto split_4;
		case _physlib_tree_command_split_x_minus_y_plus_z:
			first_end = (float)((commands[1] - k_physlib_grid_third_cell_span) * 3);
			second_start = (float)((commands[2] - k_physlib_grid_third_cell_span) * 3);
			projected_from = segment->endpoint[_ray_from](0) - segment->endpoint[_ray_from](1) + segment->endpoint[_ray_from](2);
			projected_to = segment->endpoint[_ray_to](0) - segment->endpoint[_ray_to](1) + segment->endpoint[_ray_to](2);
			goto split_4;
		case _physlib_tree_command_split_x_minus_y_minus_z:
			first_end = (float)((commands[1] - k_physlib_grid_two_thirds_cell_span) * 3);
			second_start = (float)((commands[2] - k_physlib_grid_two_thirds_cell_span) * 3);
			projected_from = segment->endpoint[_ray_from](0) - segment->endpoint[_ray_from](1) - segment->endpoint[_ray_from](2);
			projected_to = segment->endpoint[_ray_to](0) - segment->endpoint[_ray_to](1) - segment->endpoint[_ray_to](2);
			goto split_4;
		// With one split plane the children overlap by one grid step.
		case _physlib_tree_command_split_x_plane:
		case _physlib_tree_command_split_y_plane:
		case _physlib_tree_command_split_z_plane:
			axis = op - _physlib_tree_command_split_x_plane;
			second_start = (float)commands[1];
			first_end = second_start + 1.0f;
			commands += 3;
			first_offset = 0;
			second_offset = commands[-1];
			projected_from = segment->endpoint[_ray_from](axis);
			projected_to = segment->endpoint[_ray_to](axis);
			goto split;
		case _physlib_tree_command_split_x_16:
		case _physlib_tree_command_split_y_16:
		case _physlib_tree_command_split_z_16:
			axis = op - _physlib_tree_command_split_x_16;
			first_end = (float)commands[1];
			second_start = (float)commands[2];
			projected_from = segment->endpoint[_ray_from](axis);
			projected_to = segment->endpoint[_ray_to](axis);
			commands += 7;
			first_offset = PHYSLIB_SURFACE_RAY_READ_TWO_BYTES(commands - 4);
			second_offset = PHYSLIB_SURFACE_RAY_READ_TWO_BYTES(commands - 2);
			goto split;
		case _physlib_tree_command_split_x:
		case _physlib_tree_command_split_y:
		case _physlib_tree_command_split_z:
			axis = op - _physlib_tree_command_split_x;
			first_end = (float)commands[1];
			second_start = (float)commands[2];
			projected_from = segment->endpoint[_ray_from](axis);
			projected_to = segment->endpoint[_ray_to](axis);
		split_4:
			// A split command of four bytes gives one distance. The first child follows the command directly.
			second_offset = commands[3];
			commands += 4;
			first_offset = 0;
		split:
			// Both endpoints fall short of the second child.
			if (projected_to < second_start && projected_from < second_start)
			{
				commands += first_offset;
				continue;
			}
			commands += second_offset;
			// Both endpoints lie beyond the first child.
			if (projected_from > first_end && projected_to > first_end)
			{
				continue;
			}
			{
				// The ray's direction determines which child comes first.
				float const from_minus_first_end = projected_from - first_end;
				__m128 const from = segment->endpoint[_ray_from].value;
				__m128 const to = segment->endpoint[_ray_to].value;
				near_segment.endpoint[_ray_from].value = from;
				near_segment.endpoint[_ray_to].value = to;
				float const from_minus_second_start = projected_from - second_start;
				float const to_minus_first_end = projected_to - first_end;
				float const to_minus_second_start = projected_to - second_start;
				if (from_minus_first_end < to_minus_first_end)
				{
					// The near segment ends where the ray leaves the first child.
					// A segment with one end exactly on the limit stays whole.
					if (to_minus_first_end * from_minus_first_end < 0.0f)
					{
						near_segment.endpoint[_ray_to].value = physlib_tree_ray_lerp(from, to,
							from_minus_first_end / (from_minus_first_end - to_minus_first_end));
					}
					physlib_tree_walk_ray_cells(state, commands - second_offset + first_offset, &near_segment);
					if (to_minus_second_start * from_minus_second_start < 0.0f)
					{
						segment->endpoint[_ray_from].value = physlib_tree_ray_lerp(segment->endpoint[_ray_from].value, segment->endpoint[_ray_to].value,
							from_minus_second_start / (from_minus_second_start - to_minus_second_start));
					}
					// A cutoff below one puts the end of the segment at that fraction of the original ray,
					// even if the tree had clipped it nearer. An axis split then skips the second child
					// if the new end falls short of it.
					if (fraction < 1.0f)
					{
						segment->endpoint[_ray_to].value = _mm_sub_ps(physlib_tree_ray_lerp(this->ray.from, this->ray.to, fraction), tree->origin_and_scale);
						segment->endpoint[_ray_to].scale(state->scale);
						segment->endpoint[_ray_to].subtract(state->offset);
						if (axis < k_physlib_grid_axis_count && segment->endpoint[_ray_to](axis) < second_start)
						{
							return;
						}
					}
				}
				else
				{
					// A decreasing or constant projection puts the second child first.
					if (to_minus_second_start * from_minus_second_start < 0.0f)
					{
						near_segment.endpoint[_ray_to].value = physlib_tree_ray_lerp(from, to,
							from_minus_second_start / (from_minus_second_start - to_minus_second_start));
					}
					physlib_tree_walk_ray_cells(state, commands, &near_segment);
					if (to_minus_first_end * from_minus_first_end < 0.0f)
					{
						segment->endpoint[_ray_from].value = physlib_tree_ray_lerp(segment->endpoint[_ray_from].value, segment->endpoint[_ray_to].value,
							from_minus_first_end / (from_minus_first_end - to_minus_first_end));
					}
					// The cutoff sets a new end here too. An axis split skips the first child
					// if the ray now ends before it comes down to that child's limit.
					if (fraction < 1.0f)
					{
						segment->endpoint[_ray_to].value = _mm_sub_ps(physlib_tree_ray_lerp(this->ray.from, this->ray.to, fraction), tree->origin_and_scale);
						segment->endpoint[_ray_to].scale(state->scale);
						segment->endpoint[_ray_to].subtract(state->offset);
						if (axis < k_physlib_grid_axis_count && segment->endpoint[_ray_to](axis) > first_end)
						{
							return;
						}
					}
					commands += first_offset - second_offset;
				}
			}
			continue;

		// A clip command gives the range of the branch on one axis. The 24-bit limits count units of the full
		// grid and are converted to cell coordinates. The 8-bit limits below are cell coordinates already.
		case _physlib_tree_command_clip_x_24:
		case _physlib_tree_command_clip_y_24:
		case _physlib_tree_command_clip_z_24:
			axis = op - _physlib_tree_command_clip_x_24;
			low = ((float)PHYSLIB_SURFACE_RAY_READ_THREE_BYTES(commands + 1) * inverse_scale) * state->scale;
			low -= state->offset(axis);
			high = ((float)physlib_tree_ray_read_be24(commands + 4) * inverse_scale) * state->scale -
				state->offset(axis);
			commands += 7;
			goto bounds;
		case _physlib_tree_command_clip_x_8:
		case _physlib_tree_command_clip_y_8:
		case _physlib_tree_command_clip_z_8:
			axis = op - _physlib_tree_command_clip_x_8;
			low = (float)commands[1];
			high = (float)commands[2];
			commands += 3;
		bounds:
			// The branch ends here if both ends of the segment lie below the range or both lie above it.
			// Otherwise the segment is clipped where it crosses a limit. A segment that only touches
			// a limit from outside stays whole.
			{
				projected_from = segment->endpoint[_ray_from](axis);
				projected_to = segment->endpoint[_ray_to](axis);
				long low_endpoint_index;
				if (projected_from < projected_to)
				{
					if (projected_to < low)
					{
						return;
					}
					if (projected_from > high)
					{
						return;
					}
					low_endpoint_index = _ray_from;
				}
				else
				{
					if (projected_from < low)
					{
						return;
					}
					if (projected_to > high)
					{
						return;
					}
					low_endpoint_index = _ray_to;
				}
				// Both intersections use the endpoints from before clipping.
				// The high limit clips the opposite endpoint. Indexed stores match the original's code.
				__m128 const from = segment->endpoint[_ray_from].value;
				__m128 const to = segment->endpoint[_ray_to].value;
				float const from_minus_high = projected_from - high;
				float const to_minus_high = projected_to - high;
				if (from_minus_high * to_minus_high < 0.0f)
				{
					segment->endpoint[1 - low_endpoint_index].value = physlib_tree_ray_lerp(from, to,
						from_minus_high / (from_minus_high - to_minus_high));
				}
				float const from_minus_low = projected_from - low;
				float const to_minus_low = projected_to - low;
				if (from_minus_low * to_minus_low < 0.0f)
				{
					segment->endpoint[low_endpoint_index].value = physlib_tree_ray_lerp(from, to,
						from_minus_low / (from_minus_low - to_minus_low));
				}
			}
			continue;

		// Jump distances count bytes from the end of the command.
		case _physlib_tree_command_jump_8:
			commands += commands[1] + 2;
			continue;
		case _physlib_tree_command_jump_16:
			commands += PHYSLIB_SURFACE_RAY_READ_TWO_BYTES(commands + 1) + 3;
			continue;
		case _physlib_tree_command_jump_24:
			commands += PHYSLIB_SURFACE_RAY_READ_THREE_BYTES(commands + 1) + 4;
			continue;
		// Move both endpoints to the finer grid. The saved scale and offset put later cutoffs on the same grid.
		case _physlib_tree_command_rescale_1:
		case _physlib_tree_command_rescale_2:
		case _physlib_tree_command_rescale_3:
		case _physlib_tree_command_rescale_4:
		{
			s_physlib_ray_vector corner;
			corner(0) = (float)commands[1];
			corner(1) = (float)commands[2];
			corner(2) = (float)commands[3];
			corner(3) = 0.0f; // The three coordinate bytes give no offset in the fourth lane.
			segment->endpoint[_ray_from].subtract(corner);
			segment->endpoint[_ray_to].subtract(corner);
			float const factor = (float)(1 << code);
			segment->endpoint[_ray_from].scale(factor);
			segment->endpoint[_ray_to].scale(factor);
			copy.offset.value = _mm_mul_ps(physlib_tree_ray_walk_splat(factor), _mm_add_ps(state->offset.value, corner.value));
			copy.precision_bits_gained = state->precision_bits_gained + op;
			copy.scale = factor * state->scale;
			copy.values[0] = state->values[0];
			copy.key_base = state->key_base;
			state = &copy;
			commands += 4;
			continue;
		}
		// Changes to the key base stay within this branch.
		case _physlib_tree_command_add_key_base_8:
		{
			long const delta = commands[1];
			physlib_ray_get_writable_state(state, copy)->key_base += delta;
			commands += 2;
			continue;
		}
		case _physlib_tree_command_add_key_base_16:
		{
			long const delta = PHYSLIB_SURFACE_RAY_READ_TWO_BYTES(commands + 1);
			physlib_ray_get_writable_state(state, copy)->key_base += delta;
			commands += 3;
			continue;
		}
		case _physlib_tree_command_set_key_base_32:
		{
			long const new_key_base = PHYSLIB_SURFACE_RAY_READ_FOUR_BYTES(commands + 1);
			physlib_ray_get_writable_state(state, copy)->key_base = new_key_base;
			commands += 5;
			continue;
		}
		// These commands set one of the four values that go down the branch. The ray walk never uses them.
		// On the console, slots 1 through 3 write past the one-element array. The port has all four slots.
		// If this is the branch's first change of state, the walk copies the parent's state after the write.
		// Only slot zero is saved around that copy. If the command sets another slot, the walk reads an
		// uninitialized slot zero. In the port, the copy also overwrites the new value in the other slot.
		case _physlib_tree_command_set_value_8_slot_0:
		case _physlib_tree_command_set_value_8_slot_1:
		case _physlib_tree_command_set_value_8_slot_2:
		case _physlib_tree_command_set_value_8_slot_3:
		{
			long const read = commands[1];
			commands += 2;
			copy.values[op - _physlib_tree_command_set_value_8_slot_0] = read;
			goto record_value;
		}
		case _physlib_tree_command_set_value_16_slot_0:
		case _physlib_tree_command_set_value_16_slot_1:
		case _physlib_tree_command_set_value_16_slot_2:
		case _physlib_tree_command_set_value_16_slot_3:
			copy.values[op - _physlib_tree_command_set_value_16_slot_0] =
				PHYSLIB_SURFACE_RAY_READ_TWO_BYTES(commands + 1);
			commands += 3;
			goto record_value;
		case _physlib_tree_command_set_value_32_slot_0:
		case _physlib_tree_command_set_value_32_slot_1:
		case _physlib_tree_command_set_value_32_slot_2:
		case _physlib_tree_command_set_value_32_slot_3:
			copy.values[op - _physlib_tree_command_set_value_32_slot_0] =
				PHYSLIB_SURFACE_RAY_READ_FOUR_BYTES(commands + 1);
			commands += 5;
		record_value:
			value = copy.values[0];
			physlib_ray_get_writable_state(state, copy)->values[0] = value;
			continue;

		// A leaf supplies the offset to add to the current key base.
		case _physlib_tree_command_leaf_byte:
			key = commands[1];
			goto reached;
		case _physlib_tree_command_leaf_word:
			key = PHYSLIB_SURFACE_RAY_READ_TWO_BYTES(commands + 1);
			goto reached;
		case _physlib_tree_command_leaf_tribyte:
			key = PHYSLIB_SURFACE_RAY_READ_THREE_BYTES(commands + 1);
			goto reached;
		case _physlib_tree_command_leaf_dword:
		{
			// The original builds this leaf offset in place from two 16-bit halves.
			// The walk adds the key base at reached to get the full key.
			long &sum = key;
			sum = PHYSLIB_SURFACE_RAY_READ_TWO_BYTES(commands + 1) << 16;
			sum += PHYSLIB_SURFACE_RAY_READ_TWO_BYTES(commands + 3);
			goto reached;
		}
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
			key = op - _physlib_tree_command_leaf_0;
			goto reached;
		default:
			// An unknown command stops the game with a null write after the diagnostic.
			g_physlib_output_streams->first_stream()->physlib_text_stream_write_formatted("unknown command %i\n", op);
			((c_physlib_text_stream_flush_view *)g_physlib_output_streams->first_stream())->physlib_text_stream_flush_target();
			*(long *)0 = 0;
			return;
		case _physlib_tree_command_stop:
			return;
		}
	}

reached:
	// The leaf's offset and the branch's key base make the full key. The filter can reject the leaf by it.
	key += state->key_base;
	if (ray.filter != 0 && !ray.filter->accepts(&ray, collection, key).value)
	{
		return;
	}
	PORT_ONLY(__declspec(align(16))) // for the vectors of the shape
	char buffer[k_physlib_leaf_shape_buffer_size];
	// The cast removes const only because leaf_at_key is declared without it above.
	c_physlib_raycast_leaf *leaf = ((c_physlib_raycast_collection *)collection)->leaf_at_key(key, buffer);
	// A single hit replaces the cutoff even if the new fraction is larger.
	// The shape writes the normal and the fraction. The key comes from the walk.
	if (hit_output != 0)
	{
		if (!leaf->cast_ray(&ray, hit_output).value)
		{
			return;
		}
		hit = true;
		fraction_bits = hit_output->fraction_bits;
		hit_output->key = key;
	}
	else
	{
		// The callback decides how far the ray continues. Its cutoff is read even if nothing was hit.
		s_physlib_ray_leaf_context context;
		context.parent = body;
		// Only collision_cluster_trace.cpp defines s_physlib_ray_body.
		// The common body prefix gives the placement address as a word, as the leaf expects.
		context.placement = ((s_physlib_collidable_body const *)body)->placement;
		context.leaf = leaf;
		context.key = key;
		leaf->collect_hit(&ray, &context, callback);
		fraction_bits = ((s_physlib_ray_fraction const *)&callback->fraction)->bits;
	}
}

// Copies the root scale into all four lanes. The walk does the same with physlib_tree_ray_walk_splat,
// which is declared __forceinline.
inline __m128 physlib_tree_ray_splat_scale(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, k_shuffle_splat_x);
}

// Casts a ray through the surface tree and returns a true hit flag if any leaf reports a hit.
// The caller sets the initial limit in the output hit fraction before the cast.
// The walk starts with the full ray and leaves that fraction intact for the first test.
// Each reported hit updates the walk's cutoff and the output leaf key.
// The result is the closest hit only if the leaves reject hits beyond the current limit.
// A sphere, for example, overwrites the fraction regardless of its previous value.
// @retail 0x301720
s_physlib_tree_cast_answer c_physlib_tree_ray_cast::physlib_tree_cast_ray(void const *collection_, void const *tree_, void const *ray_, void *output_)
{
	// The tree shape passes its child collection and the tree header to this cast.
	collection = (c_physlib_raycast_collection const *)collection_;
	s_physlib_raycast_tree const *source = (s_physlib_raycast_tree const *)tree_;
	tree = source;
	hit_output = (s_physlib_single_ray_hit *)output_;
	// The root commands are stored inline in the tree. The assumption that they exist
	// matches the original's code.
	void const *const root = source->nodes;
	__assume(root != 0);
	fraction = 1.0f;
	s_physlib_ray_walk_state root_state;
	root_state.offset.value = _mm_setzero_ps();
	// The scale is read through the member, not through source, to match the original's code.
	inverse_scale = 1.0f / tree->origin_and_scale.m128_f32[s_physlib_raycast_tree::k_physlib_grid_scale_lane];
	float const scale = tree->origin_and_scale.m128_f32[s_physlib_raycast_tree::k_physlib_grid_scale_lane] * (1.0f / k_physlib_grid_units_per_root_step);
	root_state.scale = scale;

	// The ray view exposes both endpoints as vectors and the optional filter as a pointer.
	s_physlib_filtered_ray const *input = (s_physlib_filtered_ray const *)ray_;
	s_physlib_grid_ray grid_ray;
	// The fourth lane subtracts the scale from whatever the ray holds there. Nothing reads the result.
	grid_ray.endpoint[_ray_from].value = _mm_sub_ps(input->from, source->origin_and_scale);
	grid_ray.endpoint[_ray_to].value = _mm_sub_ps(input->to, source->origin_and_scale);
	grid_ray.endpoint[_ray_from].value = _mm_mul_ps(physlib_tree_ray_splat_scale(scale), grid_ray.endpoint[_ray_from].value);
	grid_ray.endpoint[_ray_to].value = _mm_mul_ps(physlib_tree_ray_splat_scale(scale),
		grid_ray.endpoint[_ray_to].value);
	ray.copy_from(input);
	hit = false;
	root_state.key_base = 0;
	root_state.precision_bits_gained = 0;
	root_state.values[0] = 0;
	physlib_tree_walk_ray_cells(&root_state, root, &grid_ray);
	s_physlib_tree_cast_answer result;
	result.hit = hit;
	return result;
}

// Casts a ray through the surface tree and reports hits through the caller's callback.
// The callback's cutoff is read at the start and after each leaf call, even on a miss.
// The walk starts with the full ray all the same. It applies the cutoff only after a near child: a cutoff
// below one then sets the end of the segment for the far child, and an axis split can skip that child.
// @retail 0x301800
void c_physlib_tree_ray_cast::physlib_tree_collect_ray_hits(void const *collection_, void const *tree_, s_physlib_shape_ray const *ray_, s_physlib_ray_body *body_, c_query_callback *callback_)
{
	collection = (c_physlib_raycast_collection const *)collection_;
	hit_output = 0;
	body = body_;
	callback = callback_;
	fraction_bits = ((s_physlib_ray_fraction const *)&callback_->fraction)->bits;
	s_physlib_raycast_tree const *source = (s_physlib_raycast_tree const *)tree_;
	tree = source;
	// The root commands are stored inline in the tree. The assumption that they exist
	// matches the original's code.
	void const *const root = source->nodes;
	__assume(root != 0);
	s_physlib_ray_walk_state root_state;
	root_state.offset.value = _mm_setzero_ps();
	// The scale is read through the member, not through source, to match the original's code.
	inverse_scale = 1.0f / tree->origin_and_scale.m128_f32[s_physlib_raycast_tree::k_physlib_grid_scale_lane];
	float const scale = tree->origin_and_scale.m128_f32[s_physlib_raycast_tree::k_physlib_grid_scale_lane] * (1.0f / k_physlib_grid_units_per_root_step);
	root_state.scale = scale;

	// The ray view exposes both endpoints as vectors and the optional filter as a pointer.
	s_physlib_filtered_ray const *input = (s_physlib_filtered_ray const *)ray_;
	s_physlib_grid_ray grid_ray;
	// The fourth lane subtracts the scale from whatever the ray holds there. Nothing reads the result.
	grid_ray.endpoint[_ray_from].value = _mm_sub_ps(input->from, source->origin_and_scale);
	grid_ray.endpoint[_ray_to].value = _mm_sub_ps(input->to, source->origin_and_scale);
	grid_ray.endpoint[_ray_from].value = _mm_mul_ps(physlib_tree_ray_splat_scale(scale), grid_ray.endpoint[_ray_from].value);
	grid_ray.endpoint[_ray_to].value = _mm_mul_ps(physlib_tree_ray_splat_scale(scale),
		grid_ray.endpoint[_ray_to].value);
	ray.copy_from(input);
	hit = false;
	root_state.key_base = 0;
	root_state.precision_bits_gained = 0;
	root_state.values[0] = 0;
	physlib_tree_walk_ray_cells(&root_state, root, &grid_ray);
}
