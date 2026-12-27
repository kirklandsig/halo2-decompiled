// @flags /O2 /GL-
// Ray casts use the surface tree's fixed-point grid to find candidate shapes.
// havok_tree_cast_ray saves the last hit a leaf reports. It relies on each leaf to reject
// hits beyond the current limit. havok_tree_collect_ray_hits reports hits through a
// callback that can shorten the ray. Both call havok_tree_walk_ray_cells,
// where the reached label tests the candidate shape at a leaf.
// Each grid coordinate has 16 fractional bits. The tree is a stream of commands.
// A split divides a cell into two children that can overlap.
// Each split limit is scaled by the number of coordinates in its projection (havok_tree_commands.h).
// A leaf gives the key that identifies a child shape in the collection.

#include "havok_tree_commands.h"
#include <xmmintrin.h>
#include "havok_shuffle_orders.h"
#include "havok_tree_shape.h"
#include "havok_collidable_body.h"
#include "havok_contact_queries.h"
#include "havok_text_stream.h"
#include "havok_output_streams.h"
#include "port_differences.h"

// Box and sphere queries drop the same 16 fractional bits at the root.
#define k_havok_grid_units_per_root_cell 65536.0f

static __declspec(align(16)) const float g_havok_interpolation_ones[4] = {1.0f, 1.0f, 1.0f, 1.0f};

// Ray casts read the origin and scale of c_havok_counted_tree as a single vector.
struct s_havok_raycast_tree
{
	enum { k_havok_grid_scale_lane = 3 };
	__m128 origin_and_scale;
	char before_reference_count[0x24 - 0x10]; // Includes the tree size at 0x20 in c_havok_counted_tree.
	long reference_count;
	char before_nodes[0x30 - 0x28];
	char nodes[1];
};

// The filter and the closest-hit test both return their results by value.
struct s_havok_ray_test_result
{
	s_havok_ray_test_result() {}

	bool value;
};

// The filter can reject a key before the collection builds the leaf shape.
class c_havok_ray_leaf_filter
{
public:
	virtual s_havok_ray_test_result accepts(s_havok_filtered_ray const *ray, void const *shape, long key) = 0;
};

// The callback or the last reported hit sets the cutoff along the original ray.
// Both views copy the float fraction into cutoff_fraction as a whole word.
union s_havok_ray_fraction
{
	float fraction;
	long bits;
};

struct s_havok_closest_ray_hit
{
	float normal[4];
	long key;
	long fraction;
};

CHECK_OFFSET(c_query_callback, fraction, 4);
CHECK_SIZE(s_havok_ray_fraction, sizeof(long));
CHECK_OFFSET(s_havok_closest_ray_hit, key, 0x10);
CHECK_OFFSET(s_havok_closest_ray_hit, fraction, 0x14);

// The unused entries preserve the virtual method order in havok_shape_collection.h.
// A leaf tests the ray in slots 8 and 9. The collection supplies the leaf in slot 13.
class c_havok_raycast_leaf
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
	virtual s_havok_ray_test_result cast_closest(s_havok_filtered_ray const *ray, s_havok_closest_ray_hit *hit_output) = 0;
	virtual void cast_reporting(s_havok_filtered_ray const *ray, void const *hit_info, c_query_callback *callback) = 0;
};

// The collection looks up a leaf by key and can construct it in the supplied buffer.
class c_havok_raycast_collection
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
	virtual c_havok_raycast_leaf *leaf_at_key(long key, void *buffer) = 0;
};

// The leaf receives its key from the tree and the placement from the caller's ray context.
struct s_havok_ray_leaf_context
{
	c_havok_raycast_leaf *leaf;
	long key;
	long placement;
	s_havok_ray_body *body;
};
CHECK_OFFSET(s_havok_collidable_body, placement, 8);

// Copies one scale or interpolation factor to all four lanes.
__forceinline __m128 havok_tree_ray_walk_splat(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, k_shuffle_splat_x);
}

// Subtraction and scaling update all four components in place.
struct s_havok_ray_vector
{
	__m128 value;

	void operator=(s_havok_ray_vector const &other)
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

	void subtract(s_havok_ray_vector const &other)
	{
		value = _mm_sub_ps(value, other.value);
	}

	void scale(float factor)
	{
		value = _mm_mul_ps(havok_tree_ray_walk_splat(factor), value);
	}
};

// The scale and offset convert a point to the current cell's coordinates.
// Each rescale adds its shift count to precision_bits_gained. Splitting a cell leaves it unchanged.
// Each branch also carries the base for leaf keys and values set by the command stream.
struct s_havok_ray_walk_state
{
	s_havok_ray_vector offset;
	long precision_bits_gained;
	float scale;
	long key_base;
	long values[HAVOK_TREE_VALUE_SLOTS];
};

// Both endpoints use the coordinates of the current tree level.
enum { _ray_from = 0, _ray_to = 1 };

struct s_havok_grid_ray
{
	s_havok_ray_vector endpoint[2];
};

// The command stream stores multibyte operands in big-endian order.
#define HAVOK_SURFACE_RAY_READ_TWO_BYTES(p) (((p)[0] << 8) + (p)[1])
#define HAVOK_SURFACE_RAY_READ_THREE_BYTES(p) (((((p)[0] << 8) + (p)[1]) << 8) + (p)[2])
#define HAVOK_SURFACE_RAY_READ_FOUR_BYTES(p) (((((((p)[0] << 8) + (p)[1]) << 8) + (p)[2]) << 8) + (p)[3])

// Returns the upper clip limit from three bytes. The lower limit uses a macro for the same
// calculation to match the original's code.
__forceinline long havok_tree_ray_read_be24(unsigned char const *p)
{
	long const high = p[0];
	long const middle = p[1];
	long const low = p[2];
	return (high << 16) + (middle << 8) + low;
}

// Returns a writable copy of the branch state. The walk shares the caller's state until the first change.
__forceinline s_havok_ray_walk_state *havok_ray_get_writable_state(s_havok_ray_walk_state *&state, s_havok_ray_walk_state &copy)
{
	if (state != &copy)
	{
		copy = *state;
		state = &copy;
	}
	return &copy;
}

// Returns the point at the given fraction of the segment, interpolating all four lanes together.
__forceinline __m128 havok_tree_ray_lerp(__m128 from, __m128 to, float fraction)
{
	__m128 const t = havok_tree_ray_walk_splat(fraction);
	return _mm_add_ps(_mm_mul_ps(_mm_sub_ps(*(__m128 const *)g_havok_interpolation_ones, t), from), _mm_mul_ps(t, to));
}

// Tests candidate shapes against the ray and saves the last hit a leaf reports or
// passes hits to the callback. The walk clips the segment at axis and diagonal splits.
// It visits the near child recursively. A hit there can shorten the segment before
// the walk tests the far child. Each accepted leaf receives the original ray.
// @retail 0x3009e0
void c_havok_tree_ray_cast::havok_tree_walk_ray_cells(s_havok_ray_walk_state *state, void const *branch_commands, s_havok_grid_ray *const segment)
{
	unsigned char const *commands = (unsigned char const *)branch_commands;
	s_havok_ray_walk_state copy;
	s_havok_grid_ray near_segment;
	long first_offset;
	long second_offset;
	long axis;
	long key;
	long value;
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
		unsigned char const code = *commands;
		long const op = code;
		// Diagonal splits leave axis out of range so the cutoff test skips the single-axis comparison.
		axis = _havok_grid_axis_none;
		switch (op)
		{
		case _havok_tree_command_split_y_plus_z:
			first_end = (float)(commands[1] * 2);
			second_start = (float)(commands[2] * 2);
			projected_from = segment->endpoint[_ray_from](2) + segment->endpoint[_ray_from](1);
			projected_to = segment->endpoint[_ray_to](2) + segment->endpoint[_ray_to](1);
			goto split_4;
		case _havok_tree_command_split_y_minus_z:
			first_end = (float)(commands[1] * 2 - k_havok_grid_cell_span);
			second_start = (float)(commands[2] * 2 - k_havok_grid_cell_span);
			projected_from = segment->endpoint[_ray_from](1) - segment->endpoint[_ray_from](2);
			projected_to = segment->endpoint[_ray_to](1) - segment->endpoint[_ray_to](2);
			goto split_4;
		case _havok_tree_command_split_x_plus_z:
			first_end = (float)(commands[1] * 2);
			second_start = (float)(commands[2] * 2);
			projected_from = segment->endpoint[_ray_from](2) + segment->endpoint[_ray_from](0);
			projected_to = segment->endpoint[_ray_to](2) + segment->endpoint[_ray_to](0);
			goto split_4;
		case _havok_tree_command_split_x_minus_z:
			first_end = (float)(commands[1] * 2 - k_havok_grid_cell_span);
			second_start = (float)(commands[2] * 2 - k_havok_grid_cell_span);
			projected_from = segment->endpoint[_ray_from](0) - segment->endpoint[_ray_from](2);
			projected_to = segment->endpoint[_ray_to](0) - segment->endpoint[_ray_to](2);
			goto split_4;
		case _havok_tree_command_split_x_plus_y:
			first_end = (float)(commands[1] * 2);
			second_start = (float)(commands[2] * 2);
			projected_from = segment->endpoint[_ray_from](1) + segment->endpoint[_ray_from](0);
			projected_to = segment->endpoint[_ray_to](1) + segment->endpoint[_ray_to](0);
			goto split_4;
		case _havok_tree_command_split_x_minus_y:
			first_end = (float)(commands[1] * 2 - k_havok_grid_cell_span);
			second_start = (float)(commands[2] * 2 - k_havok_grid_cell_span);
			projected_from = segment->endpoint[_ray_from](0) - segment->endpoint[_ray_from](1);
			projected_to = segment->endpoint[_ray_to](0) - segment->endpoint[_ray_to](1);
			goto split_4;
		// These splits project onto diagonals between opposite cell corners.
		case _havok_tree_command_split_x_plus_y_plus_z:
			first_end = (float)(commands[1] * 3);
			second_start = (float)(commands[2] * 3);
			projected_from = segment->endpoint[_ray_from](2) + segment->endpoint[_ray_from](1) + segment->endpoint[_ray_from](0);
			projected_to = segment->endpoint[_ray_to](2) + segment->endpoint[_ray_to](1) + segment->endpoint[_ray_to](0);
			goto split_4;
		case _havok_tree_command_split_x_plus_y_minus_z:
			first_end = (float)((commands[1] - k_havok_grid_third_cell_span) * 3);
			second_start = (float)((commands[2] - k_havok_grid_third_cell_span) * 3);
			projected_from = segment->endpoint[_ray_from](1) + segment->endpoint[_ray_from](0) - segment->endpoint[_ray_from](2);
			projected_to = segment->endpoint[_ray_to](1) + segment->endpoint[_ray_to](0) - segment->endpoint[_ray_to](2);
			goto split_4;
		case _havok_tree_command_split_x_minus_y_plus_z:
			first_end = (float)((commands[1] - k_havok_grid_third_cell_span) * 3);
			second_start = (float)((commands[2] - k_havok_grid_third_cell_span) * 3);
			projected_from = segment->endpoint[_ray_from](0) - segment->endpoint[_ray_from](1) + segment->endpoint[_ray_from](2);
			projected_to = segment->endpoint[_ray_to](0) - segment->endpoint[_ray_to](1) + segment->endpoint[_ray_to](2);
			goto split_4;
		case _havok_tree_command_split_x_minus_y_minus_z:
			first_end = (float)((commands[1] - k_havok_grid_two_thirds_cell_span) * 3);
			second_start = (float)((commands[2] - k_havok_grid_two_thirds_cell_span) * 3);
			projected_from = segment->endpoint[_ray_from](0) - segment->endpoint[_ray_from](1) - segment->endpoint[_ray_from](2);
			projected_to = segment->endpoint[_ray_to](0) - segment->endpoint[_ray_to](1) - segment->endpoint[_ray_to](2);
			goto split_4;
		// With one split plane the children overlap by one grid step.
		case _havok_tree_command_split_x_plane:
		case _havok_tree_command_split_y_plane:
		case _havok_tree_command_split_z_plane:
			axis = op - _havok_tree_command_split_x_plane;
			second_start = (float)commands[1];
			first_end = second_start + 1.0f;
			commands += 3;
			first_offset = 0;
			second_offset = commands[-1];
			projected_from = segment->endpoint[_ray_from](axis);
			projected_to = segment->endpoint[_ray_to](axis);
			goto split;
		case _havok_tree_command_split_x_16:
		case _havok_tree_command_split_y_16:
		case _havok_tree_command_split_z_16:
			axis = op - _havok_tree_command_split_x_16;
			first_end = (float)commands[1];
			second_start = (float)commands[2];
			projected_from = segment->endpoint[_ray_from](axis);
			projected_to = segment->endpoint[_ray_to](axis);
			commands += 7;
			first_offset = HAVOK_SURFACE_RAY_READ_TWO_BYTES(commands - 4);
			second_offset = HAVOK_SURFACE_RAY_READ_TWO_BYTES(commands - 2);
			goto split;
		case _havok_tree_command_split_x:
		case _havok_tree_command_split_y:
		case _havok_tree_command_split_z:
			axis = op - _havok_tree_command_split_x;
			first_end = (float)commands[1];
			second_start = (float)commands[2];
			projected_from = segment->endpoint[_ray_from](axis);
			projected_to = segment->endpoint[_ray_to](axis);
		split_4:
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
				// The high limit ends the first child and the low limit starts the second.
				float const from_minus_high = projected_from - first_end;
				__m128 const from = segment->endpoint[_ray_from].value;
				__m128 const to = segment->endpoint[_ray_to].value;
				near_segment.endpoint[_ray_from].value = from;
				near_segment.endpoint[_ray_to].value = to;
				float const from_minus_low = projected_from - second_start;
				float const to_minus_high = projected_to - first_end;
				float const to_minus_low = projected_to - second_start;
				if (from_minus_high < to_minus_high)
				{
					// Clip the far end where the ray leaves the first child.
					if (to_minus_high * from_minus_high < 0.0f)
					{
						near_segment.endpoint[_ray_to].value = havok_tree_ray_lerp(from, to,
							from_minus_high / (from_minus_high - to_minus_high));
					}
					havok_tree_walk_ray_cells(state, commands - second_offset + first_offset, &near_segment);
					if (to_minus_low * from_minus_low < 0.0f)
					{
						segment->endpoint[_ray_from].value = havok_tree_ray_lerp(segment->endpoint[_ray_from].value, segment->endpoint[_ray_to].value,
							from_minus_low / (from_minus_low - to_minus_low));
					}
					// A closer hit can put the second child out of reach.
					if (fraction < 1.0f)
					{
						segment->endpoint[_ray_to].value = _mm_sub_ps(havok_tree_ray_lerp(this->ray.from, this->ray.to, fraction), tree->origin_and_scale);
						segment->endpoint[_ray_to].scale(state->scale);
						segment->endpoint[_ray_to].subtract(state->offset);
						if (axis < k_havok_grid_axis_count && segment->endpoint[_ray_to](axis) < second_start)
						{
							return;
						}
					}
				}
				else
				{
					// A decreasing or constant projection puts the second child first.
					if (to_minus_low * from_minus_low < 0.0f)
					{
						near_segment.endpoint[_ray_to].value = havok_tree_ray_lerp(from, to,
							from_minus_low / (from_minus_low - to_minus_low));
					}
					havok_tree_walk_ray_cells(state, commands, &near_segment);
					if (to_minus_high * from_minus_high < 0.0f)
					{
						segment->endpoint[_ray_from].value = havok_tree_ray_lerp(segment->endpoint[_ray_from].value, segment->endpoint[_ray_to].value,
							from_minus_high / (from_minus_high - to_minus_high));
					}
					// The cutoff still measures distance along the original ray.
					if (fraction < 1.0f)
					{
						segment->endpoint[_ray_to].value = _mm_sub_ps(havok_tree_ray_lerp(this->ray.from, this->ray.to, fraction), tree->origin_and_scale);
						segment->endpoint[_ray_to].scale(state->scale);
						segment->endpoint[_ray_to].subtract(state->offset);
						if (axis < k_havok_grid_axis_count && segment->endpoint[_ray_to](axis) > first_end)
						{
							return;
						}
					}
					commands += first_offset - second_offset;
				}
			}
			continue;

		// Convert the 24-bit grid limits to local coordinates. The 8-bit limits below are already local.
		case _havok_tree_command_clip_x_24:
		case _havok_tree_command_clip_y_24:
		case _havok_tree_command_clip_z_24:
			axis = op - _havok_tree_command_clip_x_24;
			low = ((float)HAVOK_SURFACE_RAY_READ_THREE_BYTES(commands + 1) * inverse_scale) * state->scale;
			low -= state->offset(axis);
			high = ((float)havok_tree_ray_read_be24(commands + 4) * inverse_scale) * state->scale - state->offset(axis);
			commands += 7;
			goto bounds;
		case _havok_tree_command_clip_x_8:
		case _havok_tree_command_clip_y_8:
		case _havok_tree_command_clip_z_8:
			axis = op - _havok_tree_command_clip_x_8;
			low = (float)commands[1];
			high = (float)commands[2];
			commands += 3;
		bounds:
			// Clip the segment to the node's range on this axis.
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
					segment->endpoint[1 - low_endpoint_index].value = havok_tree_ray_lerp(from, to,
						from_minus_high / (from_minus_high - to_minus_high));
				}
				float const from_minus_low = projected_from - low;
				float const to_minus_low = projected_to - low;
				if (from_minus_low * to_minus_low < 0.0f)
				{
					segment->endpoint[low_endpoint_index].value = havok_tree_ray_lerp(from, to,
						from_minus_low / (from_minus_low - to_minus_low));
				}
			}
			continue;

		// Jump distances count bytes from the end of the command.
		case _havok_tree_command_jump_8:
			commands += commands[1] + 2;
			continue;
		case _havok_tree_command_jump_16:
			commands += HAVOK_SURFACE_RAY_READ_TWO_BYTES(commands + 1) + 3;
			continue;
		case _havok_tree_command_jump_24:
			commands += HAVOK_SURFACE_RAY_READ_THREE_BYTES(commands + 1) + 4;
			continue;
		// Move both endpoints to the finer grid. The saved scale and offset put later cutoffs on the same grid.
		case _havok_tree_command_rescale_1:
		case _havok_tree_command_rescale_2:
		case _havok_tree_command_rescale_3:
		case _havok_tree_command_rescale_4:
		{
			s_havok_ray_vector corner;
			corner(0) = (float)commands[1];
			corner(1) = (float)commands[2];
			corner(2) = (float)commands[3];
			corner(3) = 0.0f; // The three coordinate bytes give no offset in the fourth lane.
			segment->endpoint[_ray_from].subtract(corner);
			segment->endpoint[_ray_to].subtract(corner);
			float const factor = (float)(1 << code);
			segment->endpoint[_ray_from].scale(factor);
			segment->endpoint[_ray_to].scale(factor);
			copy.offset.value = _mm_mul_ps(havok_tree_ray_walk_splat(factor), _mm_add_ps(state->offset.value, corner.value));
			copy.precision_bits_gained = state->precision_bits_gained + op;
			copy.scale = factor * state->scale;
			copy.values[0] = state->values[0];
			copy.key_base = state->key_base;
			state = &copy;
			commands += 4;
			continue;
		}
		// Changes to the key base stay within this branch.
		case _havok_tree_command_add_key_base_8:
		{
			long const delta = commands[1];
			havok_ray_get_writable_state(state, copy)->key_base += delta;
			commands += 2;
			continue;
		}
		case _havok_tree_command_add_key_base_16:
		{
			long const delta = HAVOK_SURFACE_RAY_READ_TWO_BYTES(commands + 1);
			havok_ray_get_writable_state(state, copy)->key_base += delta;
			commands += 3;
			continue;
		}
		case _havok_tree_command_set_key_base_32:
		{
			long const start = HAVOK_SURFACE_RAY_READ_FOUR_BYTES(commands + 1);
			havok_ray_get_writable_state(state, copy)->key_base = start;
			commands += 5;
			continue;
		}
		// On the console, slots 1 through 3 write past the one-element array.
		// The PC version has room for all four. If the walk copies the parent's state
		// after this write, only slot zero is explicitly saved and restored.
		case _havok_tree_command_set_value_8_slot_0:
		case _havok_tree_command_set_value_8_slot_1:
		case _havok_tree_command_set_value_8_slot_2:
		case _havok_tree_command_set_value_8_slot_3:
		{
			long const read = commands[1];
			commands += 2;
			copy.values[op - _havok_tree_command_set_value_8_slot_0] = read;
			goto record_value;
		}
		case _havok_tree_command_set_value_16_slot_0:
		case _havok_tree_command_set_value_16_slot_1:
		case _havok_tree_command_set_value_16_slot_2:
		case _havok_tree_command_set_value_16_slot_3:
			copy.values[op - _havok_tree_command_set_value_16_slot_0] = HAVOK_SURFACE_RAY_READ_TWO_BYTES(commands + 1);
			commands += 3;
			goto record_value;
		case _havok_tree_command_set_value_32_slot_0:
		case _havok_tree_command_set_value_32_slot_1:
		case _havok_tree_command_set_value_32_slot_2:
		case _havok_tree_command_set_value_32_slot_3:
			copy.values[op - _havok_tree_command_set_value_32_slot_0] = HAVOK_SURFACE_RAY_READ_FOUR_BYTES(commands + 1);
			commands += 5;
		record_value:
			value = copy.values[0];
			havok_ray_get_writable_state(state, copy)->values[0] = value;
			continue;

		// A leaf supplies the offset to add to the current key base.
		case _havok_tree_command_leaf_byte:
			key = commands[1];
			goto reached;
		case _havok_tree_command_leaf_word:
			key = HAVOK_SURFACE_RAY_READ_TWO_BYTES(commands + 1);
			goto reached;
		case _havok_tree_command_leaf_tribyte:
			key = HAVOK_SURFACE_RAY_READ_THREE_BYTES(commands + 1);
			goto reached;
		case _havok_tree_command_leaf_dword:
		{
			// The original builds this leaf offset in place from two 16-bit halves.
			// The walk adds the key base at reached to get the full key.
			long &sum = key;
			sum = HAVOK_SURFACE_RAY_READ_TWO_BYTES(commands + 1) << 16;
			sum += HAVOK_SURFACE_RAY_READ_TWO_BYTES(commands + 3);
			goto reached;
		}
		// Small leaf offsets fit in the command byte itself.
		case _havok_tree_command_leaf_0:
		case _havok_tree_command_leaf_1:
		case _havok_tree_command_leaf_2:
		case _havok_tree_command_leaf_3:
		case _havok_tree_command_leaf_4:
		case _havok_tree_command_leaf_5:
		case _havok_tree_command_leaf_6:
		case _havok_tree_command_leaf_7:
		case _havok_tree_command_leaf_8:
		case _havok_tree_command_leaf_9:
		case _havok_tree_command_leaf_10:
		case _havok_tree_command_leaf_11:
		case _havok_tree_command_leaf_12:
		case _havok_tree_command_leaf_13:
		case _havok_tree_command_leaf_14:
		case _havok_tree_command_leaf_15:
		case _havok_tree_command_leaf_16:
		case _havok_tree_command_leaf_17:
		case _havok_tree_command_leaf_18:
		case _havok_tree_command_leaf_19:
		case _havok_tree_command_leaf_20:
		case _havok_tree_command_leaf_21:
		case _havok_tree_command_leaf_22:
		case _havok_tree_command_leaf_23:
		case _havok_tree_command_leaf_24:
		case _havok_tree_command_leaf_25:
		case _havok_tree_command_leaf_26:
		case _havok_tree_command_leaf_27:
		case _havok_tree_command_leaf_28:
		case _havok_tree_command_leaf_29:
		case _havok_tree_command_leaf_30:
		case _havok_tree_command_leaf_31:
			key = op - _havok_tree_command_leaf_0;
			goto reached;
		default:
			// An unknown command stops the game with a null write after the diagnostic.
			g_havok_output_streams->first_stream()->havok_text_stream_write_formatted("unknown command %i\n", op);
			((c_havok_text_stream_flush_view *)g_havok_output_streams->first_stream())->havok_text_stream_flush_target();
			*(long *)0 = 0;
			return;
		case _havok_tree_command_stop:
			return;
		}
	}

reached:
	// The filter can reject the leaf by its full key.
	key += state->key_base;
	if (ray.filter != 0 && !ray.filter->accepts(&ray, collection, key).value)
	{
		return;
	}
	PORT_ONLY(__declspec(align(16))) // for the vectors of the shape
	char buffer[k_havok_leaf_shape_buffer_size];
	// The collection lookup takes a mutable receiver even for a ray query.
	c_havok_raycast_leaf *leaf = ((c_havok_raycast_collection *)collection)->leaf_at_key(key, buffer);
	// A successful leaf test sets the limit for later branches.
	// The walk takes the new fraction without comparing it to the previous one.
	if (hit_output != 0)
	{
		if (!leaf->cast_closest(&ray, hit_output).value)
		{
			return;
		}
		hit = true;
		cutoff_fraction = hit_output->fraction;
		hit_output->key = key;
	}
	else
	{
		// The callback decides how far the ray continues.
		s_havok_ray_leaf_context info;
		info.body = body;
		// Only collision_cluster_trace.cpp defines s_havok_ray_body.
		// The common body prefix gives the placement address as a word, as the leaf expects.
		info.placement = ((s_havok_collidable_body const *)body)->placement;
		info.leaf = leaf;
		info.key = key;
		leaf->cast_reporting(&ray, &info, callback);
		cutoff_fraction = ((s_havok_ray_fraction const *)&callback->fraction)->bits;
	}
}

// Copies the root scale into all four lanes. The walk has its own broadcast helper.
inline __m128 havok_tree_ray_splat_scale(float value)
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
s_havok_tree_cast_answer c_havok_tree_ray_cast::havok_tree_cast_ray(void const *collection_, void const *tree_, void const *ray_, void *output_)
{
	// The tree shape passes the collection and command stream through the generic shape interface.
	collection = (c_havok_raycast_collection const *)collection_;
	s_havok_raycast_tree const *source = (s_havok_raycast_tree const *)tree_;
	tree = source;
	hit_output = (s_havok_closest_ray_hit *)output_;
	// The root commands are stored inline in the tree.
	void const *const root = source->nodes;
	__assume(root != 0);
	fraction = 1.0f;
	s_havok_ray_walk_state pending;
	pending.offset.value = _mm_setzero_ps();
	inverse_scale = 1.0f / tree->origin_and_scale.m128_f32[s_havok_raycast_tree::k_havok_grid_scale_lane];
	float const scale = tree->origin_and_scale.m128_f32[s_havok_raycast_tree::k_havok_grid_scale_lane] * (1.0f / k_havok_grid_units_per_root_cell);
	pending.scale = scale;

	// The ray view exposes both endpoints as vectors and the optional filter as a pointer.
	s_havok_filtered_ray const *input = (s_havok_filtered_ray const *)ray_;
	s_havok_grid_ray grid_ray;
	grid_ray.endpoint[_ray_from].value = _mm_sub_ps(input->from, source->origin_and_scale);
	grid_ray.endpoint[_ray_to].value = _mm_sub_ps(input->to, source->origin_and_scale);
	grid_ray.endpoint[_ray_from].value = _mm_mul_ps(havok_tree_ray_splat_scale(scale), grid_ray.endpoint[_ray_from].value);
	grid_ray.endpoint[_ray_to].value = _mm_mul_ps(havok_tree_ray_splat_scale(scale), grid_ray.endpoint[_ray_to].value);
	ray.copy_from(input);
	hit = false;
	pending.key_base = 0;
	pending.precision_bits_gained = 0;
	pending.values[0] = 0;
	havok_tree_walk_ray_cells(&pending, root, &grid_ray);
	s_havok_tree_cast_answer result;
	result.hit = hit;
	return result;
}

// Casts a ray through the tree and reports hits through the caller's callback.
// The walk reads the callback's cutoff at the start and after each leaf test, even on a miss.
// It starts with the full segment and applies the cutoff when continuing into the far child.
// @retail 0x301800
void c_havok_tree_ray_cast::havok_tree_collect_ray_hits(void const *collection_, void const *tree_, s_havok_shape_ray const *ray_, s_havok_ray_body *body_, c_query_callback *callback_)
{
	collection = (c_havok_raycast_collection const *)collection_;
	hit_output = 0;
	body = body_;
	callback = callback_;
	cutoff_fraction = ((s_havok_ray_fraction const *)&callback_->fraction)->bits;
	s_havok_raycast_tree const *source = (s_havok_raycast_tree const *)tree_;
	tree = source;
	// The root commands are stored inline in the tree.
	void const *const root = source->nodes;
	__assume(root != 0);
	s_havok_ray_walk_state pending;
	pending.offset.value = _mm_setzero_ps();
	inverse_scale = 1.0f / tree->origin_and_scale.m128_f32[s_havok_raycast_tree::k_havok_grid_scale_lane];
	float const scale = tree->origin_and_scale.m128_f32[s_havok_raycast_tree::k_havok_grid_scale_lane] * (1.0f / k_havok_grid_units_per_root_cell);
	pending.scale = scale;

	// The ray view exposes both endpoints as vectors and the optional filter as a pointer.
	s_havok_filtered_ray const *input = (s_havok_filtered_ray const *)ray_;
	s_havok_grid_ray grid_ray;
	grid_ray.endpoint[_ray_from].value = _mm_sub_ps(input->from, source->origin_and_scale);
	grid_ray.endpoint[_ray_to].value = _mm_sub_ps(input->to, source->origin_and_scale);
	grid_ray.endpoint[_ray_from].value = _mm_mul_ps(havok_tree_ray_splat_scale(scale), grid_ray.endpoint[_ray_from].value);
	grid_ray.endpoint[_ray_to].value = _mm_mul_ps(havok_tree_ray_splat_scale(scale), grid_ray.endpoint[_ray_to].value);
	ray.copy_from(input);
	hit = false;
	pending.key_base = 0;
	pending.precision_bits_gained = 0;
	pending.values[0] = 0;
	havok_tree_walk_ray_cells(&pending, root, &grid_ray);
}
