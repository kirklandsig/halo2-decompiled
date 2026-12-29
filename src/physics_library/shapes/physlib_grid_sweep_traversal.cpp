// @flags /O2 /GL-
// A box sweep traces the path of a box center through a tree of cells encoded as a stream of commands.
// The grid uses fixed-point coordinates, with 65536 steps per root cell unit.
// The box half extents widen each cell along the path. At each eligible leaf (a cell with a shape key),
// the moving shape and the leaf shape select the collision test.
// Nearly all of the file is one function, physlib_grid_walk_sweep_cells, a loop over the commands. Its cases meet at
// five labels: split_with_byte_offset reads the distance to the second child and runs on into split,
// split follows one child or visits both, bounds clips the path to a cell, record_value
// stores a value and reached tests a leaf.
#include <xmmintrin.h>
#include "physlib_shuffle_orders.h"
#include "physlib_grid_sweep.h"
#include "physlib_agent_table.h"
#include "physlib_text_stream.h"
#include "physlib_output_streams.h"

#include "physlib_tree_commands.h"

static __declspec(align(16)) const float g_physlib_interpolation_ones[k_physlib_matrix_lane_count] = {1.0f, 1.0f, 1.0f, 1.0f};

// The fourth component of the origin gives the number of fixed-point units per world unit.
struct s_physlib_sweep_grid_basis
{
	__m128 origin;
};

struct s_physlib_sweep_filter_result
{
	s_physlib_sweep_filter_result() {}

	bool value;
};

// A leaf supplies its shape kind for the collision table. The empty slots stand for the methods before
// shape_kind in c_shape_query_base and keep it in its place in the virtual table.
class c_physlib_sweep_leaf
{
public:
	virtual void destructor_slot() {}
	virtual void copy_name_slot() {}
	virtual void set_name_slot() {}
	virtual void get_type_descriptor_slot() {}
	virtual void add_referenced_object_slot() {}
	virtual long shape_kind() = 0;
};

// leaf_at_key returns an existing shape or builds one in the caller's temporary buffer. It is make_shape of
// c_physlib_shape_collection in physlib_shape_collection.h. The empty slots stand for the methods before it there.
class c_physlib_sweep_collection
{
public:
	virtual void destructor_slot() {}
	virtual void copy_name_slot() {}
	virtual void set_name_slot() {}
	virtual void get_type_descriptor_slot() {}
	virtual void add_referenced_object_slot() {}
	virtual void shape_kind_slot() {}
	virtual void get_bounds_slot() {}
	virtual void reach_slot() {}
	virtual void cast_ray_slot() {}
	virtual void collect_hit_slot() {}
	virtual void child_count_slot() {}
	virtual void first_key_slot() {}
	virtual void next_key_slot() {}
	virtual c_physlib_sweep_leaf *leaf_at_key(long key, void *buffer) = 0;
};

// The shape that holds the grid. Its collection supplies the shape for each leaf key.
struct s_physlib_sweep_tree_shape
{
	char reference_header_and_user_value[0xc];
	c_physlib_sweep_collection *collection;
};

// The body whose grid the box goes through. placement points to two vectors followed by the body's transform.
// The vectors hold the centers of mass for a rigid body or the bounds for a placed query volume.
// The transform starts 0x20 bytes from that address. Each leaf inherits the address.
struct s_physlib_sweep_target_body
{
	s_physlib_sweep_tree_shape *shape;
	long key;
	long placement;
};

struct s_physlib_grid_cast_input;

// Returns true if the sweep may test this leaf. The filter checks the key before the walk fetches the shape.
class c_physlib_sweep_leaf_filter
{
public:
	virtual s_physlib_sweep_filter_result accepts(s_physlib_grid_cast_input *cast_input, void const *swept, s_physlib_sweep_target_body const *body,
		c_physlib_sweep_collection *collection, long key) = 0;
};

// One leaf as a body for the collision test, with the body it belongs to.
struct s_physlib_sweep_leaf_body
{
	c_physlib_sweep_leaf *leaf;
	long key;
	long placement;
	s_physlib_sweep_target_body const *body;
};

typedef void (__cdecl *s_physlib_grid_leaf_cast)(void const *swept, s_physlib_sweep_leaf_body const *leaf, s_physlib_grid_cast_input *cast_input,
	void *collector, long start_collector);

// The walk reads only these two fields. The leaf test receives the entire cast input.
struct s_physlib_grid_cast_input
{
	s_physlib_collision_dispatcher *table;
	c_physlib_sweep_leaf_filter *filter;
};

// This view of s_physlib_grid_sweep_input exposes the cast filter and the target body at each leaf.
struct s_physlib_tree_cast_input
{
	__m128 start;
	__m128 end;
	__m128 half_extents;
	s_physlib_grid_cast_input *cast;
	void const *swept_body;
	s_physlib_sweep_target_body const *tree_body;
};

// The collector can shorten the sweep by lowering the fraction of the path still worth testing.
struct s_physlib_sweep_hit_limit
{
	long collector_vtable;
	float fraction;
};

// The command stream stores multibyte operands in big-endian order, most significant byte first.
#define PHYSLIB_GRID_SWEEP_READ_TWO_BYTES(p) (((p)[0] << 8) + (p)[1])
#define PHYSLIB_GRID_SWEEP_READ_THREE_BYTES(p) (((((p)[0] << 8) + (p)[1]) << 8) + (p)[2])
#define PHYSLIB_GRID_SWEEP_READ_FOUR_BYTES(p) (((((((p)[0] << 8) + (p)[1]) << 8) + (p)[2]) << 8) + (p)[3])

// Gives the same number as PHYSLIB_GRID_SWEEP_READ_THREE_BYTES. The bounds of a cell use it.
__forceinline long physlib_grid_read_be24(unsigned char const *bytes)
{
	long const high = bytes[0];
	long const middle = bytes[1];
	long const low = bytes[2];
	return (high << 16) + (middle << 8) + low;
}

// Copy the state on the first change so a recursive visit leaves its sibling's state intact.
__forceinline s_physlib_grid_sweep_state *physlib_sweep_get_writable_state(s_physlib_grid_sweep_state *&state, s_physlib_grid_sweep_state &copy)
{
	if (state != &copy)
	{
		copy = *state;
		state = &copy;
	}
	return &copy;
}

__forceinline __m128 physlib_grid_broadcast_scalar(float const &value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, k_shuffle_splat_x);
}

__forceinline __m128 physlib_grid_interpolate_endpoints(__m128 from, __m128 to, float fraction)
{
	// The aligned array supplies four ones for the complementary weight.
	__m128 const weight = physlib_grid_broadcast_scalar(fraction);
	return _mm_add_ps(_mm_mul_ps(_mm_sub_ps(*(__m128 const *)g_physlib_interpolation_ones, weight), from), _mm_mul_ps(weight, to));
}

__forceinline void physlib_grid_subtract_offset(__m128 &value, __m128 const &offset)
{
	value = _mm_sub_ps(value, offset);
}

__forceinline void physlib_grid_scale_endpoint(__m128 &value, float factor)
{
	__m128 const single = _mm_set_ss(factor);
	value = _mm_mul_ps(_mm_shuffle_ps(single, single, k_shuffle_splat_x), value);
}

// Follows the box through the grid and tests the moving shape against each eligible leaf.
// The box selects the leaves to visit. The linear cast tests the moving shape for contact
// with the leaf shape along the straight path.
// The walk clips and rescales the supplied segment in place despite the const pointer.
// The caller must pass a copy it can discard.
// On an axis split, a closer hit in the child visited first can shorten the segment enough to skip the other child.
// @retail 0x301a60
void c_physlib_grid_sweep_traversal::physlib_grid_walk_sweep_cells(s_physlib_grid_sweep_state *walk, char const *cells, s_physlib_segment const *segment)
{
	// Command bytes, including offsets above 127, are unsigned.
	unsigned char const *commands = (unsigned char const *)cells;
	s_physlib_grid_sweep_state copy;
	s_physlib_segment child_segment;
	long first_offset;
	long second_offset;
	long key;
	long value;
	float first_end;
	float second_start;
	float reach;
	float start_projection;
	float end_projection;
	float low;
	float high;
	for (;;)
	{
		unsigned char const code = *commands;
		long const op = code;
		long axis = _physlib_grid_axis_none;
		switch (op)
		{
		// Diagonal splits project both endpoints onto a sum or difference of coordinates.
		// Multiply each limit by the number of axes, then subtract 255 for each negative term.
		// For two axes, the reach of the box is the sum of its half extents on them, doubled like the limits.
		case _physlib_tree_command_split_y_plus_z:
			reach = walk->half_extents.value.m128_f32[2] + walk->half_extents.value.m128_f32[1];
			reach += reach;
			second_start = (float)(commands[2] * 2) - reach;
			first_end = (float)(commands[1] * 2) + reach;
			start_projection = segment->start.m128_f32[2] + segment->start.m128_f32[1];
			end_projection = segment->end.m128_f32[2] + segment->end.m128_f32[1];
			goto split_with_byte_offset;
		case _physlib_tree_command_split_y_minus_z:
			reach = walk->half_extents.value.m128_f32[2] + walk->half_extents.value.m128_f32[1];
			reach += reach;
			second_start = (float)(commands[2] * 2 - k_physlib_grid_cell_span) - reach;
			first_end = (float)(commands[1] * 2 - k_physlib_grid_cell_span) + reach;
			start_projection = segment->start.m128_f32[1] - segment->start.m128_f32[2];
			end_projection = segment->end.m128_f32[1] - segment->end.m128_f32[2];
			goto split_with_byte_offset;
		case _physlib_tree_command_split_x_plus_z:
			reach = walk->half_extents.value.m128_f32[2] + walk->half_extents.value.m128_f32[0];
			reach += reach;
			second_start = (float)(commands[2] * 2) - reach;
			first_end = (float)(commands[1] * 2) + reach;
			start_projection = segment->start.m128_f32[2] + segment->start.m128_f32[0];
			end_projection = segment->end.m128_f32[2] + segment->end.m128_f32[0];
			goto split_with_byte_offset;
		case _physlib_tree_command_split_x_minus_z:
			reach = walk->half_extents.value.m128_f32[2] + walk->half_extents.value.m128_f32[0];
			reach += reach;
			second_start = (float)(commands[2] * 2 - k_physlib_grid_cell_span) - reach;
			first_end = (float)(commands[1] * 2 - k_physlib_grid_cell_span) + reach;
			start_projection = segment->start.m128_f32[0] - segment->start.m128_f32[2];
			end_projection = segment->end.m128_f32[0] - segment->end.m128_f32[2];
			goto split_with_byte_offset;
		case _physlib_tree_command_split_x_plus_y:
			reach = walk->half_extents.value.m128_f32[1] + walk->half_extents.value.m128_f32[0];
			reach += reach;
			second_start = (float)(commands[2] * 2) - reach;
			first_end = (float)(commands[1] * 2) + reach;
			start_projection = segment->start.m128_f32[1] + segment->start.m128_f32[0];
			end_projection = segment->end.m128_f32[1] + segment->end.m128_f32[0];
			goto split_with_byte_offset;
		case _physlib_tree_command_split_x_minus_y:
			reach = walk->half_extents.value.m128_f32[1] + walk->half_extents.value.m128_f32[0];
			reach += reach;
			second_start = (float)(commands[2] * 2 - k_physlib_grid_cell_span) - reach;
			first_end = (float)(commands[1] * 2 - k_physlib_grid_cell_span) + reach;
			start_projection = segment->start.m128_f32[0] - segment->start.m128_f32[1];
			end_projection = segment->end.m128_f32[0] - segment->end.m128_f32[1];
			goto split_with_byte_offset;
		// All three-axis splits share the same box reach.
		case _physlib_tree_command_split_x_plus_y_plus_z:
			reach = walk->diagonal_reach;
			second_start = (float)(commands[2] * 3) - reach;
			first_end = (float)(commands[1] * 3) + reach;
			start_projection = segment->start.m128_f32[2] + segment->start.m128_f32[1] + segment->start.m128_f32[0];
			end_projection = segment->end.m128_f32[2] + segment->end.m128_f32[1] + segment->end.m128_f32[0];
			goto split_with_byte_offset;
		case _physlib_tree_command_split_x_plus_y_minus_z:
			reach = walk->diagonal_reach;
			second_start = (float)((commands[2] - k_physlib_grid_third_cell_span) * 3) - reach;
			first_end = (float)((commands[1] - k_physlib_grid_third_cell_span) * 3) + reach;
			start_projection = segment->start.m128_f32[1] + segment->start.m128_f32[0] - segment->start.m128_f32[2];
			end_projection = segment->end.m128_f32[1] + segment->end.m128_f32[0] - segment->end.m128_f32[2];
			goto split_with_byte_offset;
		case _physlib_tree_command_split_x_minus_y_plus_z:
			reach = walk->diagonal_reach;
			second_start = (float)((commands[2] - k_physlib_grid_third_cell_span) * 3);
			second_start -= reach;
			first_end = (float)((commands[1] - k_physlib_grid_third_cell_span) * 3) + reach;
			start_projection = segment->start.m128_f32[0] - segment->start.m128_f32[1] + segment->start.m128_f32[2];
			end_projection = segment->end.m128_f32[0] - segment->end.m128_f32[1] + segment->end.m128_f32[2];
			goto split_with_byte_offset;
		case _physlib_tree_command_split_x_minus_y_minus_z:
			reach = walk->diagonal_reach;
			second_start = (float)((commands[2] - k_physlib_grid_two_thirds_cell_span) * 3) - reach;
			first_end = (float)((commands[1] - k_physlib_grid_two_thirds_cell_span) * 3) + reach;
			start_projection = segment->start.m128_f32[0] - segment->start.m128_f32[1] - segment->start.m128_f32[2];
			end_projection = segment->end.m128_f32[0] - segment->end.m128_f32[1] - segment->end.m128_f32[2];
			goto split_with_byte_offset;
		// The first form of axis split stores one coordinate. The first child ends one cell unit
		// beyond the start of the second before the box widens both limits.
		// The other forms store two limits and either two 16-bit offsets or one 8-bit offset.
		case _physlib_tree_command_split_x_plane:
		case _physlib_tree_command_split_y_plane:
		case _physlib_tree_command_split_z_plane:
		{
			axis = op - _physlib_tree_command_split_x_plane;
			second_start = (float)commands[1];
			first_end = second_start + 1.0f;
			commands += 3;
			first_offset = 0;
			second_offset = commands[-1];
			second_start -= walk->half_extents.value.m128_f32[axis];
			first_end += walk->half_extents.value.m128_f32[axis];
			start_projection = segment->start.m128_f32[axis];
			end_projection = segment->end.m128_f32[axis];
			goto split;
		}
		case _physlib_tree_command_split_x_16:
		case _physlib_tree_command_split_y_16:
		case _physlib_tree_command_split_z_16:
			axis = op - _physlib_tree_command_split_x_16;
			second_start = (float)commands[2];
			second_start -= walk->half_extents.value.m128_f32[axis];
			first_end = (float)commands[1] + walk->half_extents.value.m128_f32[axis];
			start_projection = segment->start.m128_f32[axis];
			end_projection = segment->end.m128_f32[axis];
			commands += 7;
			first_offset = PHYSLIB_GRID_SWEEP_READ_TWO_BYTES(commands - 4);
			second_offset = PHYSLIB_GRID_SWEEP_READ_TWO_BYTES(commands - 2);
			goto split;
		case _physlib_tree_command_split_x:
		case _physlib_tree_command_split_y:
		case _physlib_tree_command_split_z:
			axis = op - _physlib_tree_command_split_x;
			second_start = (float)commands[2] - walk->half_extents.value.m128_f32[axis];
			first_end = (float)commands[1] + walk->half_extents.value.m128_f32[axis];
			start_projection = segment->start.m128_f32[axis];
			end_projection = segment->end.m128_f32[axis];
		// The first child starts right after these four bytes, the second as many bytes later as the last of them says.
		split_with_byte_offset:
			second_offset = commands[3];
			commands += 4;
			first_offset = 0;
		// first_end is the upper limit of the first child and second_start the lower limit
		// of the second. The widened intervals can overlap. Travel direction decides the visit order.
		split:
			// If both endpoints fall short of the second child, follow only the first.
			if (end_projection < second_start && start_projection < second_start)
			{
				commands += first_offset;
				continue;
			}
			commands += second_offset;
			// If both endpoints lie beyond the first child, stay on the second branch.
			if (start_projection > first_end && end_projection > first_end)
			{
				continue;
			}
			{
				float const start_minus_high = start_projection - first_end;
				__m128 const start = segment->start;
				__m128 const end = segment->end;
				child_segment.start = start;
				child_segment.end = end;
				float const start_minus_low = start_projection - second_start;
				float const end_minus_high = end_projection - first_end;
				float const end_minus_low = end_projection - second_start;
				if (start_minus_high < end_minus_high)
				{
					// Clip the copy at the exit from the first child.
					if (end_minus_high * start_minus_high < 0.0f)
					{
						child_segment.end = physlib_grid_interpolate_endpoints(start, end, start_minus_high / (start_minus_high - end_minus_high));
					}
					physlib_grid_walk_sweep_cells(walk, (char const *)(commands - second_offset + first_offset), &child_segment);
					// The remaining sweep starts where the box enters the second child.
					if (end_minus_low * start_minus_low < 0.0f)
					{
						((s_physlib_segment *)segment)->start = physlib_grid_interpolate_endpoints(
							segment->start, segment->end, start_minus_low / (start_minus_low - end_minus_low));
					}
					if (hit_fraction < last_applied_fraction)
					{
						last_applied_fraction = hit_fraction;
						// The hit fraction refers to the full input path. Convert its endpoint back to this cell.
						((s_physlib_segment *)segment)->end = _mm_sub_ps(
							physlib_grid_interpolate_endpoints(input->start, input->end, hit_fraction), grid->origin);
						physlib_grid_scale_endpoint(((s_physlib_segment *)segment)->end, walk->scale);
						physlib_grid_subtract_offset(((s_physlib_segment *)segment)->end, walk->offset.value);
						if (axis < k_physlib_grid_axis_count && segment->end.m128_f32[axis] < second_start)
						{
							return;
						}
					}
				}
				else
				{
					// A decreasing or constant projection puts the second child first.
					if (end_minus_low * start_minus_low < 0.0f)
					{
						child_segment.end = physlib_grid_interpolate_endpoints(start, end, start_minus_low / (start_minus_low - end_minus_low));
					}
					physlib_grid_walk_sweep_cells(walk, (char const *)commands, &child_segment);
					if (end_minus_high * start_minus_high < 0.0f)
					{
						((s_physlib_segment *)segment)->start = physlib_grid_interpolate_endpoints(
							segment->start, segment->end, start_minus_high / (start_minus_high - end_minus_high));
					}
					// A closer hit can put the first child out of reach.
					if (hit_fraction < last_applied_fraction)
					{
						last_applied_fraction = hit_fraction;
						((s_physlib_segment *)segment)->end = _mm_sub_ps(
							physlib_grid_interpolate_endpoints(input->start, input->end, hit_fraction), grid->origin);
						physlib_grid_scale_endpoint(((s_physlib_segment *)segment)->end, walk->scale);
						physlib_grid_subtract_offset(((s_physlib_segment *)segment)->end, walk->offset.value);
						if (axis < k_physlib_grid_axis_count && segment->end.m128_f32[axis] > first_end)
						{
							return;
						}
					}
					commands += first_offset - second_offset;
				}
			}
			continue;
		// The 24-bit limits use grid coordinates. The shorter form below uses local coordinates.
		case _physlib_tree_command_clip_x_24:
		case _physlib_tree_command_clip_y_24:
		case _physlib_tree_command_clip_z_24:
		{
			axis = op - _physlib_tree_command_clip_x_24;
			unsigned char const *const low_bytes = commands + 1;
			float const from_low = ((float)physlib_grid_read_be24(low_bytes) * world_units_per_fixed_point_unit()) * walk->scale
				- walk->offset.value.m128_f32[axis];
			low = from_low - walk->half_extents.value.m128_f32[axis];
			high = ((float)physlib_grid_read_be24(commands + 4) * world_units_per_grid_unit) * walk->scale
				- walk->offset.value.m128_f32[axis] + walk->half_extents.value.m128_f32[axis];
			commands += 7;
			goto bounds;
		}
		case _physlib_tree_command_clip_x_8:
		case _physlib_tree_command_clip_y_8:
		case _physlib_tree_command_clip_z_8:
			axis = op - _physlib_tree_command_clip_x_8;
			low = (float)commands[1];
			low -= walk->half_extents.value.m128_f32[axis];
			high = (float)commands[2] + walk->half_extents.value.m128_f32[axis];
			commands += 3;
		bounds:
			// Reject a miss or clip the endpoints in travel order.
			{
				start_projection = segment->start.m128_f32[axis];
				end_projection = segment->end.m128_f32[axis];
				long flip;
				if (start_projection < end_projection)
				{
					if (end_projection < low)
					{
						return;
					}
					if (start_projection > high)
					{
						return;
					}
					flip = 0;
				}
				else
				{
					if (start_projection < low)
					{
						return;
					}
					if (end_projection > high)
					{
						return;
					}
					flip = 1;
				}
				__m128 const start = segment->start;
				__m128 const end = segment->end;
				float const start_minus_high = start_projection - high;
				float const end_minus_high = end_projection - high;
				if (start_minus_high * end_minus_high < 0.0f)
				{
					// The adjacent vectors are start and end. For increasing coordinates, clip end
					// at the high limit and start at the low limit. For decreasing coordinates,
					// flip exchanges those choices. The high limit uses 1 - flip and the low limit uses flip.
					// Indexing both stores keeps the original instruction sequence.
					(&((s_physlib_segment *)segment)->start)[1 - flip] =
						physlib_grid_interpolate_endpoints(start, end, start_minus_high / (start_minus_high - end_minus_high));
				}
				float const start_minus_low = start_projection - low;
				float const end_minus_low = end_projection - low;
				if (start_minus_low * end_minus_low < 0.0f)
				{
					(&((s_physlib_segment *)segment)->start)[flip] =
						physlib_grid_interpolate_endpoints(start, end, start_minus_low / (start_minus_low - end_minus_low));
				}
			}
			continue;
		// Jump distances count bytes from the end of the command.
		case _physlib_tree_command_jump_8:
			commands += commands[1] + 2;
			continue;
		case _physlib_tree_command_jump_16:
			commands += PHYSLIB_GRID_SWEEP_READ_TWO_BYTES(commands + 1) + 3;
			continue;
		case _physlib_tree_command_jump_24:
			commands += PHYSLIB_GRID_SWEEP_READ_THREE_BYTES(commands + 1) + 4;
			continue;
		// Move the origin to the encoded corner and increase precision by one to four bits.
		case _physlib_tree_command_rescale_1:
		case _physlib_tree_command_rescale_2:
		case _physlib_tree_command_rescale_3:
		case _physlib_tree_command_rescale_4:
		{
			__m128 corner;
			corner.m128_f32[0] = (float)commands[1];
			corner.m128_f32[1] = (float)commands[2];
			corner.m128_f32[2] = (float)commands[3];
			// The corner shifts only the three spatial coordinates.
			corner.m128_f32[3] = 0.0f;
			float const factor = (float)(1 << code);
			__m128 const factor4 = physlib_grid_broadcast_scalar(factor);
			physlib_grid_subtract_offset(((s_physlib_segment *)segment)->start, corner);
			physlib_grid_subtract_offset(((s_physlib_segment *)segment)->end, corner);
			((s_physlib_segment *)segment)->start = _mm_mul_ps(segment->start, factor4);
			((s_physlib_segment *)segment)->end = _mm_mul_ps(segment->end, factor4);
			// The box and its reach follow the new scale.
			copy.offset.value = _mm_mul_ps(_mm_add_ps(walk->offset.value, corner), factor4);
			copy.precision_bits = walk->precision_bits + op;
			copy.scale = factor * walk->scale;
			copy.half_extents.value = _mm_mul_ps(factor4, walk->half_extents.value);
			copy.diagonal_reach = factor * walk->diagonal_reach;
			copy.values[0] = walk->values[0];
			copy.key_base = walk->key_base;
			walk = &copy;
			commands += 4;
			continue;
		}
		// Adjust or replace the base added to leaf keys in this branch.
		case _physlib_tree_command_add_key_base_8:
		{
			long const delta = commands[1];
			physlib_sweep_get_writable_state(walk, copy)->key_base += delta;
			commands += 2;
			continue;
		}
		case _physlib_tree_command_add_key_base_16:
		{
			long const delta = PHYSLIB_GRID_SWEEP_READ_TWO_BYTES(commands + 1);
			physlib_sweep_get_writable_state(walk, copy)->key_base += delta;
			commands += 3;
			continue;
		}
		case _physlib_tree_command_set_key_base_32:
		{
			long const new_key_base = PHYSLIB_GRID_SWEEP_READ_FOUR_BYTES(commands + 1);
			physlib_sweep_get_writable_state(walk, copy)->key_base = new_key_base;
			commands += 5;
			continue;
		}
		// These commands store values in the branch state. The sweep never uses them to select or test a leaf.
		// Commands select one of four slots. The PC version has room for all four. The console has only
		// slot zero, and any other slot writes past the array, as in the original code.
		// record_value saves slot zero before the first request for writable state can overwrite copy
		// with the parent's state.
		case _physlib_tree_command_set_value_8_slot_0:
		case _physlib_tree_command_set_value_8_slot_1:
		case _physlib_tree_command_set_value_8_slot_2:
		case _physlib_tree_command_set_value_8_slot_3:
		{
			long const slot_value = commands[1];
			commands += 2;
			copy.values[op - _physlib_tree_command_set_value_8_slot_0] = slot_value;
			goto record_value;
		}
		case _physlib_tree_command_set_value_16_slot_0:
		case _physlib_tree_command_set_value_16_slot_1:
		case _physlib_tree_command_set_value_16_slot_2:
		case _physlib_tree_command_set_value_16_slot_3:
			copy.values[op - _physlib_tree_command_set_value_16_slot_0] =
				PHYSLIB_GRID_SWEEP_READ_TWO_BYTES(commands + 1);
			commands += 3;
			goto record_value;
		case _physlib_tree_command_set_value_32_slot_0:
		case _physlib_tree_command_set_value_32_slot_1:
		case _physlib_tree_command_set_value_32_slot_2:
		case _physlib_tree_command_set_value_32_slot_3:
			copy.values[op - _physlib_tree_command_set_value_32_slot_0] =
				PHYSLIB_GRID_SWEEP_READ_FOUR_BYTES(commands + 1);
			commands += 5;
		record_value:
			value = copy.values[0];
			physlib_sweep_get_writable_state(walk, copy)->values[0] = value;
			continue;
		// Leaf keys are relative to the branch base. Keys below 32 can fit in the opcode.
		case _physlib_tree_command_leaf_byte:
			key = commands[1];
			goto reached;
		case _physlib_tree_command_leaf_word:
			key = PHYSLIB_GRID_SWEEP_READ_TWO_BYTES(commands + 1);
			goto reached;
		case _physlib_tree_command_leaf_tribyte:
			key = PHYSLIB_GRID_SWEEP_READ_THREE_BYTES(commands + 1);
			goto reached;
		case _physlib_tree_command_leaf_dword:
		{
			long &sum = key;
			sum = PHYSLIB_GRID_SWEEP_READ_TWO_BYTES(commands + 1) << 16;
			sum += PHYSLIB_GRID_SWEEP_READ_TWO_BYTES(commands + 3);
			goto reached;
		}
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
			g_physlib_output_streams->first_stream()->physlib_text_stream_write_formatted("unknown command %i\n", op);
			((c_physlib_text_stream_flush_view *)g_physlib_output_streams->first_stream())->physlib_text_stream_flush_target();
			// The write to address zero stops the game on purpose.
			*(long *)0 = 0;
			return;
		case _physlib_tree_command_stop:
			return;
		}
	}

// Filter the reached leaf key, fetch its shape and dispatch the linear cast.
reached:
	{
		key += walk->key_base;
		c_physlib_sweep_collection *collection = input->tree_body->shape->collection;
		if (!input->cast->filter->accepts(input->cast, input->swept_body, input->tree_body, collection, key).value)
		{
			return;
		}
		char buffer[k_physlib_leaf_shape_buffer_size];
		c_physlib_sweep_leaf *leaf = collection->leaf_at_key(key, buffer);
		s_physlib_sweep_leaf_body leaf_body;
		s_physlib_sweep_target_body const *body = input->tree_body;
		leaf_body.body = body;
		leaf_body.placement = body->placement;
		leaf_body.leaf = leaf;
		leaf_body.key = key;
		long const leaf_type = leaf->shape_kind();
		s_physlib_grid_cast_input *cast_input = input->cast;
		// Each row covers 32 leaf types for one moving shape type. The table omits callback parameter types.
		((s_physlib_grid_leaf_cast)cast_input->table->handler_tables[_physlib_agent_handler_linear_cast]
			[swept_shape_type][leaf_type])(input->swept_body, &leaf_body, cast_input, collector, start_collector);
		// The collector sets how far the sweep continues.
		hit_fraction = collector->fraction;
	}
}
