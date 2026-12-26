// @flags /O2 /GL-
// Havok starts a closest-point search with support vertices from both convex shapes.
// The tree queries also read command streams to find the first and last leaf offsets.

#include <xmmintrin.h>
#include "havok_tree_visibility.h"
#include "havok_query_transform.h"
#include "havok_convex_search.h"
#include "havok_tree_commands.h"
#include "havok_text_stream.h"
#include "havok_output_streams.h"

enum
{
	k_triangle_corner_count = 3,
	k_havok_unused_vertex_id = 0xffff
};

// The mask flips the sign in all four lanes.
__declspec(align(16)) static const unsigned long direction_sign_mask[4] = {
	0x80000000, 0x80000000, 0x80000000, 0x80000000
};

// The low 16 bits of the fourth lane hold the vertex ID.
union s_havok_tagged_support_vertex
{
	__m128 point;
	struct
	{
		float xyz[3];
		unsigned short id;
	} vertex;
};

// This view of c_havok_pair_support_shape in havok_convex_pair.h has the slots for support queries to match
// the original's code.
#define c_havok_pair_support_query_view c_havok_pair_support_shape
class c_havok_pair_support_query_view
{
public:
	virtual void destroy() {}
	virtual void copy_name() {}
	virtual void set_name() {}
	virtual void get_type_descriptor() {}
	virtual void add_referenced_object() {}
	virtual void slot_5() {}
	virtual void slot_6() {}
	virtual void slot_7() {}
	virtual void slot_8() {}
	virtual void slot_9() {}
	virtual void slot_10() {}
	virtual void slot_11() {}
	virtual void support(__m128 const *direction, s_havok_tagged_support_vertex *out) const {}
	virtual void slot_13() {}
	// Slot 14 supplies the shape's first vertex. For a box this is the positive corner.
	virtual void get_first_vertex(__m128 *out) const {}
	// The search uses a signed corner limit. A sphere returns 1, a capsule 2 and a triangle 3.
	// A return value of -1 means there is no limit.
	virtual signed char vertex_limit() const { return 0; }
};
#undef c_havok_pair_support_query_view

// The triangle's three corners follow a 16-byte header.
struct s_havok_pair_search_triangle
{
	char unknown0[0x10];
	__m128 corners[k_triangle_corner_count];
};

struct s_havok_transformed_triangle_corner
{
	__m128 value;

	void set_transformed(c_query_transform const *transform, __m128 const *point)
	{
		__m128 p = *point;
		__m128 z = _mm_add_ps(_mm_mul_ps(transform->axes[2], _mm_shuffle_ps(p, p, 0xaa)), transform->position);
		__m128 y = _mm_mul_ps(transform->axes[1], _mm_shuffle_ps(p, p, 0x55));
		__m128 x = _mm_mul_ps(transform->axes[0], _mm_shuffle_ps(p, p, 0x00));
		value = _mm_add_ps(_mm_add_ps(x, y), z);
	}
};

inline __m128 havok_convex_seed_cross3(__m128 const &a, __m128 const &b)
{
	return _mm_sub_ps(
		_mm_mul_ps(_mm_shuffle_ps(a, a, 0xc9), _mm_shuffle_ps(b, b, 0xd2)),
		_mm_mul_ps(_mm_shuffle_ps(a, a, 0xd2), _mm_shuffle_ps(b, b, 0xc9)));
}

// Starts the closest-point search with one support vertex from each shape.
// The first query follows the line between the shapes' first vertices. The second searches back
// from the second shape's first vertex toward the support point just found.
// @retail 0x2fefd0
void s_havok_convex_search_state::start(c_havok_pair_support_shape const *first, c_havok_pair_support_shape const *second, c_query_transform const *transform)
{
	__m128 first_reference_vertex;
	first->get_first_vertex(&first_reference_vertex);
	__m128 second_reference_vertex;
	second->get_first_vertex(&second_reference_vertex);
	c_transformed_point second_reference_in_first;
	second_reference_in_first.transform(transform, &second_reference_vertex);
	__m128 direction = _mm_sub_ps(second_reference_in_first.value, first_reference_vertex);
	s_havok_tagged_support_vertex first_vertex;
	first->support(&direction, &first_vertex);
	first_id = first_vertex.vertex.id;
	direction = _mm_sub_ps(second_reference_in_first.value, first_vertex.point);
	s_havok_turned_direction local_direction;
	local_direction.inverse_rotate(transform, &direction);
	local_direction.value = _mm_xor_ps(local_direction.value, *(__m128 const *)direction_sign_mask);
	s_havok_tagged_support_vertex second_vertex;
	second->support(&local_direction.value, &second_vertex);
	second_id = second_vertex.vertex.id;
	third_id = k_havok_unused_vertex_id;
	fourth_id = k_havok_unused_vertex_id;
	first_count = 1;
	second_count = 1;
	first_vertex_limit = first->vertex_limit();
	second_vertex_limit = second->vertex_limit();
}

// Starts the closest-point search with the triangle's corners and one support vertex from the first shape.
// The search turns the triangle normal toward that shape's first vertex and queries support along it.
// Corner IDs are byte offsets.
// @retail 0x2ff0c0
void s_havok_convex_search_state::havok_convex_start_triangle_search(c_havok_pair_support_shape const *first, s_havok_pair_search_triangle const *triangle, c_query_transform const *transform)
{
	second_id = 0;
	third_id = sizeof(__m128);
	fourth_id = 2 * sizeof(__m128);
	s_havok_transformed_triangle_corner corners[k_triangle_corner_count];
	__m128 const *corner = triangle->corners;
	s_havok_transformed_triangle_corner *placed = corners;
	for (int count = k_triangle_corner_count; count != 0; count--)
	{
		placed->set_transformed(transform, corner);
		placed++;
		corner++;
	}
	__m128 const edge_01 = _mm_sub_ps(corners[1].value, corners[0].value);
	__m128 const edge_12 = _mm_sub_ps(corners[2].value, corners[1].value);
	__m128 normal = havok_convex_seed_cross3(edge_01, edge_12);

	__m128 first_reference_vertex;
	first->get_first_vertex(&first_reference_vertex);
	__m128 const product = _mm_mul_ps(_mm_sub_ps(first_reference_vertex, corners[0].value), normal);
	if (_mm_movemask_ps(_mm_add_ss(_mm_shuffle_ps(product, product, 0xaa),
		_mm_add_ss(_mm_shuffle_ps(product, product, 0x55), product))) & 1)
	{
		normal = _mm_xor_ps(normal, *(__m128 const *)direction_sign_mask);
	}
	s_havok_tagged_support_vertex vertex;
	first->support(&normal, &vertex);
	first_id = vertex.vertex.id;
	first_count = 1;
	second_count = k_triangle_corner_count;
	first_vertex_limit = first->vertex_limit();
	second_vertex_limit = k_triangle_corner_count;
}

// Each walk copies the position on the first write and reuses that copy so the caller's position stays unchanged.
__forceinline s_havok_tree_position *havok_tree_get_writable_position(s_havok_tree_position const *&position, s_havok_tree_position &copy)
{
	if (position != &copy)
	{
		copy = *position;
		position = &copy;
	}
	return &copy;
}

// The command stream stores multibyte operands in big-endian order.
#define HAVOK_LEAF_READ_TWO_BYTES(p) (((p)[0] << 8) + (p)[1])
#define HAVOK_LEAF_READ_THREE_BYTES(p) (((((p)[0] << 8) + (p)[1]) << 8) + (p)[2])
#define HAVOK_LEAF_READ_FOUR_BYTES(p) (((((((p)[0] << 8) + (p)[1]) << 8) + (p)[2]) << 8) + (p)[3])

// Follow the last branch at each split. At the leaf, add its offset to the running offset
// and append the sum to the list.
// @retail 0x2ff210
void c_havok_tree_node_collector::havok_tree_append_last_leaf(s_havok_tree_position const *position, unsigned char const *commands)
{
	s_havok_tree_position copy;
	long offset;
	long slot_zero_value;
	for (;;)
	{
		unsigned char const *p = commands;
		long const opcode = *p;
		switch (opcode)
		{
		case _havok_tree_command_split_x: case _havok_tree_command_split_y: case _havok_tree_command_split_z:
		case _havok_tree_command_split_y_plus_z: case _havok_tree_command_split_y_minus_z: case _havok_tree_command_split_x_plus_z:
		case _havok_tree_command_split_x_minus_z: case _havok_tree_command_split_x_plus_y: case _havok_tree_command_split_x_minus_y:
		case _havok_tree_command_split_x_plus_y_plus_z: case _havok_tree_command_split_x_plus_y_minus_z: case _havok_tree_command_split_x_minus_y_plus_z:
		case _havok_tree_command_split_x_minus_y_minus_z:
			commands = p + p[3] + 4;
			continue;
		case _havok_tree_command_split_x_plane:
		case _havok_tree_command_split_y_plane:
		case _havok_tree_command_split_z_plane:
			commands = p + p[2] + 3;
			continue;
		// The second 16-bit offset leads to the last branch.
		case _havok_tree_command_split_x_16:
		case _havok_tree_command_split_y_16:
		case _havok_tree_command_split_z_16:
			commands = p + HAVOK_LEAF_READ_TWO_BYTES(p + 5) + 7;
			continue;
		// The walk skips bounds because it never tests for overlap.
		case _havok_tree_command_clip_x_8:
		case _havok_tree_command_clip_y_8:
		case _havok_tree_command_clip_z_8:
			commands = p + 3;
			continue;
		case _havok_tree_command_clip_x_24:
		case _havok_tree_command_clip_y_24:
		case _havok_tree_command_clip_z_24:
			commands = p + 7;
			continue;
		case _havok_tree_command_jump_8:
			commands = p + p[1] + 2;
			continue;
		case _havok_tree_command_jump_16:
			commands = p + HAVOK_LEAF_READ_TWO_BYTES(p + 1) + 3;
			continue;
		case _havok_tree_command_jump_24:
			commands = p + HAVOK_LEAF_READ_THREE_BYTES(p + 1) + 4;
			continue;
		case _havok_tree_command_rescale_1:
		case _havok_tree_command_rescale_2:
		case _havok_tree_command_rescale_3:
		case _havok_tree_command_rescale_4:
			commands = p + 4;
			continue;
		// Each branch carries its own base for leaf offsets.
		case _havok_tree_command_add_key_base_8:
		{
			long const delta = p[1];
			havok_tree_get_writable_position(position, copy)->offset += delta;
			commands = p + 2;
			continue;
		}
		case _havok_tree_command_add_key_base_16:
		{
			long const delta = HAVOK_LEAF_READ_TWO_BYTES(p + 1);
			havok_tree_get_writable_position(position, copy)->offset += delta;
			commands = p + 3;
			continue;
		}
		case _havok_tree_command_set_key_base_32:
		{
			long const start = HAVOK_LEAF_READ_FOUR_BYTES(p + 1);
			havok_tree_get_writable_position(position, copy)->offset = start;
			commands = p + 5;
			continue;
		}
		// The command selects one of four slots. As in the original, slots 1 through 3
		// fall beyond the single declared entry. Only the first value carries forward.
		case _havok_tree_command_set_value_8_slot_0:
		case _havok_tree_command_set_value_8_slot_1:
		case _havok_tree_command_set_value_8_slot_2:
		case _havok_tree_command_set_value_8_slot_3:
			commands = p + 2;
			copy.values[opcode - _havok_tree_command_set_value_8_slot_0] = commands[-1];
			break;
		case _havok_tree_command_set_value_16_slot_0:
		case _havok_tree_command_set_value_16_slot_1:
		case _havok_tree_command_set_value_16_slot_2:
		case _havok_tree_command_set_value_16_slot_3:
			copy.values[opcode - _havok_tree_command_set_value_16_slot_0] = HAVOK_LEAF_READ_TWO_BYTES(p + 1);
			commands = p + 3;
			break;
		case _havok_tree_command_set_value_32_slot_0:
		case _havok_tree_command_set_value_32_slot_1:
		case _havok_tree_command_set_value_32_slot_2:
		case _havok_tree_command_set_value_32_slot_3:
			copy.values[opcode - _havok_tree_command_set_value_32_slot_0] = HAVOK_LEAF_READ_FOUR_BYTES(p + 1);
			commands = p + 5;
			break;
		default:
			g_havok_output_streams->first_stream()->havok_text_stream_write_formatted("unknown command %i\n", opcode);
			((c_havok_text_stream_flush_view *)g_havok_output_streams->first_stream())->havok_text_stream_flush_target();
			*(long *)0 = 0;
			return;
		case _havok_tree_command_stop:
			return;
		case _havok_tree_command_leaf_byte:
			offset = p[1];
			goto found;
		case _havok_tree_command_leaf_word:
			offset = HAVOK_LEAF_READ_TWO_BYTES(p + 1);
			goto found;
		case _havok_tree_command_leaf_tribyte:
			offset = HAVOK_LEAF_READ_THREE_BYTES(p + 1);
			goto found;
		case _havok_tree_command_leaf_dword:
		{
			long &sum = offset;
			sum = HAVOK_LEAF_READ_TWO_BYTES(p + 1) << 16;
			sum += HAVOK_LEAF_READ_TWO_BYTES(p + 3);
			goto found;
		}
		// Leaf offsets below 32 fit in the opcode.
		case _havok_tree_command_leaf_0: case _havok_tree_command_leaf_1: case _havok_tree_command_leaf_2:
		case _havok_tree_command_leaf_3: case _havok_tree_command_leaf_4: case _havok_tree_command_leaf_5:
		case _havok_tree_command_leaf_6: case _havok_tree_command_leaf_7: case _havok_tree_command_leaf_8:
		case _havok_tree_command_leaf_9: case _havok_tree_command_leaf_10: case _havok_tree_command_leaf_11:
		case _havok_tree_command_leaf_12: case _havok_tree_command_leaf_13: case _havok_tree_command_leaf_14:
		case _havok_tree_command_leaf_15: case _havok_tree_command_leaf_16: case _havok_tree_command_leaf_17:
		case _havok_tree_command_leaf_18: case _havok_tree_command_leaf_19: case _havok_tree_command_leaf_20:
		case _havok_tree_command_leaf_21: case _havok_tree_command_leaf_22: case _havok_tree_command_leaf_23:
		case _havok_tree_command_leaf_24: case _havok_tree_command_leaf_25: case _havok_tree_command_leaf_26:
		case _havok_tree_command_leaf_27: case _havok_tree_command_leaf_28: case _havok_tree_command_leaf_29:
		case _havok_tree_command_leaf_30: case _havok_tree_command_leaf_31:
			offset = opcode - _havok_tree_command_leaf_0;
			goto found;
		}
		slot_zero_value = copy.values[0];
		havok_tree_get_writable_position(position, copy)->values[0] = slot_zero_value;
	}
found:
	offsets->append(position->offset + offset);
}

// Follow the first branch at each split. Only commands 0x10 through 0x1c and 0x20 through 0x25
// can select different offsets from those used for the last leaf.
// @retail 0x2ff570
void c_havok_tree_node_collector::havok_tree_append_first_leaf(s_havok_tree_position const *position, unsigned char const *commands)
{
	s_havok_tree_position copy;
	long offset;
	long slot_zero_value;
	for (;;)
	{
		unsigned char const *p = commands;
		long const opcode = *p;
		switch (opcode)
		{
		case _havok_tree_command_split_x: case _havok_tree_command_split_y: case _havok_tree_command_split_z:
		case _havok_tree_command_split_y_plus_z: case _havok_tree_command_split_y_minus_z: case _havok_tree_command_split_x_plus_z:
		case _havok_tree_command_split_x_minus_z: case _havok_tree_command_split_x_plus_y: case _havok_tree_command_split_x_minus_y:
		case _havok_tree_command_split_x_plus_y_plus_z: case _havok_tree_command_split_x_plus_y_minus_z: case _havok_tree_command_split_x_minus_y_plus_z:
		case _havok_tree_command_split_x_minus_y_minus_z:
			commands = p + 4;
			continue;
		case _havok_tree_command_split_x_plane:
		case _havok_tree_command_split_y_plane:
		case _havok_tree_command_split_z_plane:
			commands = p + 3;
			continue;
		// The first 16-bit offset leads to the first branch.
		case _havok_tree_command_split_x_16:
		case _havok_tree_command_split_y_16:
		case _havok_tree_command_split_z_16:
			commands = p + HAVOK_LEAF_READ_TWO_BYTES(p + 3) + 7;
			continue;
		// The walk skips bounds because it never tests for overlap.
		case _havok_tree_command_clip_x_8:
		case _havok_tree_command_clip_y_8:
		case _havok_tree_command_clip_z_8:
			commands = p + 3;
			continue;
		case _havok_tree_command_clip_x_24:
		case _havok_tree_command_clip_y_24:
		case _havok_tree_command_clip_z_24:
			commands = p + 7;
			continue;
		case _havok_tree_command_jump_8:
			commands = p + p[1] + 2;
			continue;
		case _havok_tree_command_jump_16:
			commands = p + HAVOK_LEAF_READ_TWO_BYTES(p + 1) + 3;
			continue;
		case _havok_tree_command_jump_24:
			commands = p + HAVOK_LEAF_READ_THREE_BYTES(p + 1) + 4;
			continue;
		case _havok_tree_command_rescale_1:
		case _havok_tree_command_rescale_2:
		case _havok_tree_command_rescale_3:
		case _havok_tree_command_rescale_4:
			commands = p + 4;
			continue;
		// Each branch carries its own base for leaf offsets.
		case _havok_tree_command_add_key_base_8:
		{
			long const delta = p[1];
			havok_tree_get_writable_position(position, copy)->offset += delta;
			commands = p + 2;
			continue;
		}
		case _havok_tree_command_add_key_base_16:
		{
			long const delta = HAVOK_LEAF_READ_TWO_BYTES(p + 1);
			havok_tree_get_writable_position(position, copy)->offset += delta;
			commands = p + 3;
			continue;
		}
		case _havok_tree_command_set_key_base_32:
		{
			long const start = HAVOK_LEAF_READ_FOUR_BYTES(p + 1);
			havok_tree_get_writable_position(position, copy)->offset = start;
			commands = p + 5;
			continue;
		}
		// The command selects one of four slots. As in the original, slots 1 through 3
		// fall beyond the single declared entry. Only the first value carries forward.
		case _havok_tree_command_set_value_8_slot_0:
		case _havok_tree_command_set_value_8_slot_1:
		case _havok_tree_command_set_value_8_slot_2:
		case _havok_tree_command_set_value_8_slot_3:
			commands = p + 2;
			copy.values[opcode - _havok_tree_command_set_value_8_slot_0] = commands[-1];
			break;
		case _havok_tree_command_set_value_16_slot_0:
		case _havok_tree_command_set_value_16_slot_1:
		case _havok_tree_command_set_value_16_slot_2:
		case _havok_tree_command_set_value_16_slot_3:
			copy.values[opcode - _havok_tree_command_set_value_16_slot_0] = HAVOK_LEAF_READ_TWO_BYTES(p + 1);
			commands = p + 3;
			break;
		case _havok_tree_command_set_value_32_slot_0:
		case _havok_tree_command_set_value_32_slot_1:
		case _havok_tree_command_set_value_32_slot_2:
		case _havok_tree_command_set_value_32_slot_3:
			copy.values[opcode - _havok_tree_command_set_value_32_slot_0] = HAVOK_LEAF_READ_FOUR_BYTES(p + 1);
			commands = p + 5;
			break;
		default:
			g_havok_output_streams->first_stream()->havok_text_stream_write_formatted("unknown command %i\n", opcode);
			((c_havok_text_stream_flush_view *)g_havok_output_streams->first_stream())->havok_text_stream_flush_target();
			*(long *)0 = 0;
			return;
		case _havok_tree_command_stop:
			return;
		case _havok_tree_command_leaf_byte:
			offset = p[1];
			goto found;
		case _havok_tree_command_leaf_word:
			offset = HAVOK_LEAF_READ_TWO_BYTES(p + 1);
			goto found;
		case _havok_tree_command_leaf_tribyte:
			offset = HAVOK_LEAF_READ_THREE_BYTES(p + 1);
			goto found;
		case _havok_tree_command_leaf_dword:
		{
			long &sum = offset;
			sum = HAVOK_LEAF_READ_TWO_BYTES(p + 1) << 16;
			sum += HAVOK_LEAF_READ_TWO_BYTES(p + 3);
			goto found;
		}
		// Leaf offsets below 32 fit in the opcode.
		case _havok_tree_command_leaf_0: case _havok_tree_command_leaf_1: case _havok_tree_command_leaf_2:
		case _havok_tree_command_leaf_3: case _havok_tree_command_leaf_4: case _havok_tree_command_leaf_5:
		case _havok_tree_command_leaf_6: case _havok_tree_command_leaf_7: case _havok_tree_command_leaf_8:
		case _havok_tree_command_leaf_9: case _havok_tree_command_leaf_10: case _havok_tree_command_leaf_11:
		case _havok_tree_command_leaf_12: case _havok_tree_command_leaf_13: case _havok_tree_command_leaf_14:
		case _havok_tree_command_leaf_15: case _havok_tree_command_leaf_16: case _havok_tree_command_leaf_17:
		case _havok_tree_command_leaf_18: case _havok_tree_command_leaf_19: case _havok_tree_command_leaf_20:
		case _havok_tree_command_leaf_21: case _havok_tree_command_leaf_22: case _havok_tree_command_leaf_23:
		case _havok_tree_command_leaf_24: case _havok_tree_command_leaf_25: case _havok_tree_command_leaf_26:
		case _havok_tree_command_leaf_27: case _havok_tree_command_leaf_28: case _havok_tree_command_leaf_29:
		case _havok_tree_command_leaf_30: case _havok_tree_command_leaf_31:
			offset = opcode - _havok_tree_command_leaf_0;
			goto found;
		}
		slot_zero_value = copy.values[0];
		havok_tree_get_writable_position(position, copy)->values[0] = slot_zero_value;
	}
found:
	offsets->append(position->offset + offset);
}
