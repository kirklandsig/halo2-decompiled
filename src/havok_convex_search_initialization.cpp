// @flags /O2 /GL-
// Havok starts a closest-point search with support vertices from both convex shapes.
// The tree queries also read command streams to find the first and last leaf offsets.

#include <xmmintrin.h>
#include "havok_growable_array.h"
#include "havok_text_stream.h"
#include "havok_convex_search_initialization.h"

// The mask flips the sign in all four lanes.
__declspec(align(16)) static const unsigned long direction_sign_mask[4] = {
	0x80000000, 0x80000000, 0x80000000, 0x80000000
};

struct c_query_transform
{
	__m128 axes[3];
	__m128 position;
};

struct c_transformed_point
{
	__m128 value;
	void transform(const void *matrix, const __m128 *point);
};

struct s_havok_turned_direction
{
	__m128 value;
	void inverse_rotate(const c_query_transform *matrix, const __m128 *direction);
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

class c_havok_pair_support_shape
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void slot_5() {}
	virtual void slot_6() {}
	virtual void slot_7() {}
	virtual void slot_8() {}
	virtual void slot_9() {}
	virtual void slot_10() {}
	virtual void slot_11() {}
	virtual void support(__m128 const *direction, s_havok_tagged_support_vertex *out) const {}
	virtual void slot_13() {}
	virtual void centre(__m128 *out) const {}
	// The search uses a signed corner limit. A sphere returns 1, a capsule 2 and a triangle 3.
	// A return value of -1 means there is no limit.
	virtual signed char slot_15() const { return 0; }
};

// The triangle's three corners follow a 16-byte header.
struct s_havok_pair_search_triangle
{
	char unknown0[0x10];
	__m128 corners[3];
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

struct s_havok_convex_search_state
{
	unsigned short first_id;
	unsigned short second_id;
	unsigned short third_id;
	unsigned short fourth_id;
	bool first_count;
	unsigned char second_count;
	// The search reads both flags as signed corner limits.
	signed char first_vertex_limit;
	signed char second_vertex_limit;

	void start(c_havok_pair_support_shape const *first, c_havok_pair_support_shape const *second, c_query_transform const *transform);
	void havok_convex_start_triangle_search(c_havok_pair_support_shape const *first, s_havok_pair_search_triangle const *triangle, c_query_transform const *transform);
};

// Choose the first support vertex toward the second centre. In the second shape's frame,
// choose its support vertex toward the first vertex. The two unused IDs are 0xffff.
// @retail 0x2fefd0
void s_havok_convex_search_state::start(c_havok_pair_support_shape const *first, c_havok_pair_support_shape const *second, c_query_transform const *transform)
{
	__m128 first_centre;
	first->centre(&first_centre);
	__m128 second_centre;
	second->centre(&second_centre);
	c_transformed_point second_world;
	second_world.transform(transform, &second_centre);
	__m128 direction = _mm_sub_ps(second_world.value, first_centre);
	s_havok_tagged_support_vertex first_vertex;
	first->support(&direction, &first_vertex);
	first_id = first_vertex.vertex.id;
	direction = _mm_sub_ps(second_world.value, first_vertex.point);
	s_havok_turned_direction local;
	local.inverse_rotate(transform, &direction);
	local.value = _mm_xor_ps(local.value, *(__m128 const *)direction_sign_mask);
	s_havok_tagged_support_vertex second_vertex;
	second->support(&local.value, &second_vertex);
	second_id = second_vertex.vertex.id;
	third_id = 0xffff;
	fourth_id = 0xffff;
	first_count = true;
	second_count = true;
	first_vertex_limit = first->slot_15();
	second_vertex_limit = second->slot_15();
}

// Transform all three corners into the first shape's frame. Turn the normal toward that shape's
// centre and use it to select the support vertex. The corner IDs are byte offsets.
// @retail 0x2ff0c0
void s_havok_convex_search_state::havok_convex_start_triangle_search(c_havok_pair_support_shape const *first, s_havok_pair_search_triangle const *triangle, c_query_transform const *transform)
{
	second_id = 0;
	third_id = 0x10;
	fourth_id = 0x20;
	s_havok_transformed_triangle_corner corners[3];
	__m128 const *corner = triangle->corners;
	s_havok_transformed_triangle_corner *placed = corners;
	for (int count = 3; count != 0; count--)
	{
		placed->set_transformed(transform, corner);
		placed++;
		corner++;
	}
	__m128 const ab = _mm_sub_ps(corners[1].value, corners[0].value);
	__m128 const cb = _mm_sub_ps(corners[2].value, corners[1].value);
	__m128 normal = havok_convex_seed_cross3(ab, cb);

	__m128 centre;
	first->centre(&centre);
	__m128 const product = _mm_mul_ps(_mm_sub_ps(centre, corners[0].value), normal);
	if (_mm_movemask_ps(_mm_add_ss(_mm_shuffle_ps(product, product, 0xaa), _mm_add_ss(_mm_shuffle_ps(product, product, 0x55), product))) & 1)
	{
		normal = _mm_xor_ps(normal, *(__m128 const *)direction_sign_mask);
	}
	s_havok_tagged_support_vertex vertex;
	first->support(&normal, &vertex);
	first_id = vertex.vertex.id;
	first_count = true;
	second_count = 3;
	first_vertex_limit = first->slot_15();
	second_vertex_limit = 3;
}

// The second slot supplies the stream for reporting and flushing command errors.
class c_havok_output_stream_source
{
public:
	virtual void slot_0() {}
	virtual c_havok_text_stream *slot_1() { return 0; }
};

c_havok_output_stream_source *g_havok_output_streams;

struct c_havok_text_stream_flush_view
{
	long havok_text_stream_flush_target();
};

struct s_havok_tree_position
{
	long offset;
	long values[1];
};

HAVOK_GROWABLE_ARRAY(s_havok_tree_leaf_offsets, long);

// Keep the caller's position until the first write, then direct later changes to the same local copy.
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

class c_havok_tree_node_collector
{
public:
	s_havok_tree_leaf_offsets *offsets;

	void havok_tree_append_last_leaf(s_havok_tree_position const *position, unsigned char const *commands);
	void havok_tree_append_first_leaf(s_havok_tree_position const *position, unsigned char const *commands);
};

// Follow the last branch at each split. At the leaf, add its offset to the running offset
// and append the sum to the list.
// @retail 0x2ff210
void c_havok_tree_node_collector::havok_tree_append_last_leaf(s_havok_tree_position const *position, unsigned char const *commands)
{
	s_havok_tree_position copy;
	long offset;
	long value;
	for (;;)
	{
		unsigned char const *p = commands;
		long const op = *p;
		switch (op)
		{
		case 0x10: case 0x11: case 0x12: case 0x13: case 0x14: case 0x15: case 0x16:
		case 0x17: case 0x18: case 0x19: case 0x1a: case 0x1b: case 0x1c:
			commands = p + p[3] + 4;
			continue;
		case 0x20:
		case 0x21:
		case 0x22:
			commands = p + p[2] + 3;
			continue;
		case 0x23:
		case 0x24:
		case 0x25:
			commands = p + HAVOK_LEAF_READ_TWO_BYTES(p + 5) + 7;
			continue;
		case 0x26:
		case 0x27:
		case 0x28:
			commands = p + 3;
			continue;
		case 0x29:
		case 0x2a:
		case 0x2b:
			commands = p + 7;
			continue;
		case 0x05:
			commands = p + p[1] + 2;
			continue;
		case 0x06:
			commands = p + HAVOK_LEAF_READ_TWO_BYTES(p + 1) + 3;
			continue;
		case 0x07:
			commands = p + HAVOK_LEAF_READ_THREE_BYTES(p + 1) + 4;
			continue;
		case 0x01:
		case 0x02:
		case 0x03:
		case 0x04:
			commands = p + 4;
			continue;
		case 0x09:
		{
			long const delta = p[1];
			havok_tree_get_writable_position(position, copy)->offset += delta;
			commands = p + 2;
			continue;
		}
		case 0x0a:
		{
			long const delta = HAVOK_LEAF_READ_TWO_BYTES(p + 1);
			havok_tree_get_writable_position(position, copy)->offset += delta;
			commands = p + 3;
			continue;
		}
		case 0x0b:
		{
			long const start = HAVOK_LEAF_READ_FOUR_BYTES(p + 1);
			havok_tree_get_writable_position(position, copy)->offset = start;
			commands = p + 5;
			continue;
		}
		// The command selects one of four slots. As in the original, slots 1 through 3
		// fall beyond the single declared entry. Only the first value carries forward.
		case 0x60:
		case 0x61:
		case 0x62:
		case 0x63:
			commands = p + 2;
			copy.values[op - 0x60] = commands[-1];
			break;
		case 0x64:
		case 0x65:
		case 0x66:
		case 0x67:
			copy.values[op - 0x64] = HAVOK_LEAF_READ_TWO_BYTES(p + 1);
			commands = p + 3;
			break;
		case 0x68:
		case 0x69:
		case 0x6a:
		case 0x6b:
			copy.values[op - 0x68] = HAVOK_LEAF_READ_FOUR_BYTES(p + 1);
			commands = p + 5;
			break;
		default:
			g_havok_output_streams->slot_1()->havok_text_stream_write_formatted("unknown command %i\n", op);
			((c_havok_text_stream_flush_view *)g_havok_output_streams->slot_1())->havok_text_stream_flush_target();
			*(long *)0 = 0;
			return;
		case 0x00:
			return;
		case 0x50:
			offset = p[1];
			goto found;
		case 0x51:
			offset = HAVOK_LEAF_READ_TWO_BYTES(p + 1);
			goto found;
		case 0x52:
			offset = HAVOK_LEAF_READ_THREE_BYTES(p + 1);
			goto found;
		case 0x53:
		{
			long &sum = offset;
			sum = HAVOK_LEAF_READ_TWO_BYTES(p + 1) << 16;
			sum += HAVOK_LEAF_READ_TWO_BYTES(p + 3);
			goto found;
		}
		case 0x30: case 0x31: case 0x32: case 0x33: case 0x34: case 0x35: case 0x36: case 0x37:
		case 0x38: case 0x39: case 0x3a: case 0x3b: case 0x3c: case 0x3d: case 0x3e: case 0x3f:
		case 0x40: case 0x41: case 0x42: case 0x43: case 0x44: case 0x45: case 0x46: case 0x47:
		case 0x48: case 0x49: case 0x4a: case 0x4b: case 0x4c: case 0x4d: case 0x4e: case 0x4f:
			offset = op - 0x30;
			goto found;
		}
		value = copy.values[0];
		havok_tree_get_writable_position(position, copy)->values[0] = value;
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
	long value;
	for (;;)
	{
		unsigned char const *p = commands;
		long const op = *p;
		switch (op)
		{
		case 0x10: case 0x11: case 0x12: case 0x13: case 0x14: case 0x15: case 0x16:
		case 0x17: case 0x18: case 0x19: case 0x1a: case 0x1b: case 0x1c:
			commands = p + 4;
			continue;
		case 0x20:
		case 0x21:
		case 0x22:
			commands = p + 3;
			continue;
		case 0x23:
		case 0x24:
		case 0x25:
			commands = p + HAVOK_LEAF_READ_TWO_BYTES(p + 3) + 7;
			continue;
		case 0x26:
		case 0x27:
		case 0x28:
			commands = p + 3;
			continue;
		case 0x29:
		case 0x2a:
		case 0x2b:
			commands = p + 7;
			continue;
		case 0x05:
			commands = p + p[1] + 2;
			continue;
		case 0x06:
			commands = p + HAVOK_LEAF_READ_TWO_BYTES(p + 1) + 3;
			continue;
		case 0x07:
			commands = p + HAVOK_LEAF_READ_THREE_BYTES(p + 1) + 4;
			continue;
		case 0x01:
		case 0x02:
		case 0x03:
		case 0x04:
			commands = p + 4;
			continue;
		case 0x09:
		{
			long const delta = p[1];
			havok_tree_get_writable_position(position, copy)->offset += delta;
			commands = p + 2;
			continue;
		}
		case 0x0a:
		{
			long const delta = HAVOK_LEAF_READ_TWO_BYTES(p + 1);
			havok_tree_get_writable_position(position, copy)->offset += delta;
			commands = p + 3;
			continue;
		}
		case 0x0b:
		{
			long const start = HAVOK_LEAF_READ_FOUR_BYTES(p + 1);
			havok_tree_get_writable_position(position, copy)->offset = start;
			commands = p + 5;
			continue;
		}
		// The command selects one of four slots. As in the original, slots 1 through 3
		// fall beyond the single declared entry. Only the first value carries forward.
		case 0x60:
		case 0x61:
		case 0x62:
		case 0x63:
			commands = p + 2;
			copy.values[op - 0x60] = commands[-1];
			break;
		case 0x64:
		case 0x65:
		case 0x66:
		case 0x67:
			copy.values[op - 0x64] = HAVOK_LEAF_READ_TWO_BYTES(p + 1);
			commands = p + 3;
			break;
		case 0x68:
		case 0x69:
		case 0x6a:
		case 0x6b:
			copy.values[op - 0x68] = HAVOK_LEAF_READ_FOUR_BYTES(p + 1);
			commands = p + 5;
			break;
		default:
			g_havok_output_streams->slot_1()->havok_text_stream_write_formatted("unknown command %i\n", op);
			((c_havok_text_stream_flush_view *)g_havok_output_streams->slot_1())->havok_text_stream_flush_target();
			*(long *)0 = 0;
			return;
		case 0x00:
			return;
		case 0x50:
			offset = p[1];
			goto found;
		case 0x51:
			offset = HAVOK_LEAF_READ_TWO_BYTES(p + 1);
			goto found;
		case 0x52:
			offset = HAVOK_LEAF_READ_THREE_BYTES(p + 1);
			goto found;
		case 0x53:
		{
			long &sum = offset;
			sum = HAVOK_LEAF_READ_TWO_BYTES(p + 1) << 16;
			sum += HAVOK_LEAF_READ_TWO_BYTES(p + 3);
			goto found;
		}
		case 0x30: case 0x31: case 0x32: case 0x33: case 0x34: case 0x35: case 0x36: case 0x37:
		case 0x38: case 0x39: case 0x3a: case 0x3b: case 0x3c: case 0x3d: case 0x3e: case 0x3f:
		case 0x40: case 0x41: case 0x42: case 0x43: case 0x44: case 0x45: case 0x46: case 0x47:
		case 0x48: case 0x49: case 0x4a: case 0x4b: case 0x4c: case 0x4d: case 0x4e: case 0x4f:
			offset = op - 0x30;
			goto found;
		}
		value = copy.values[0];
		havok_tree_get_writable_position(position, copy)->values[0] = value;
	}
found:
	offsets->append(position->offset + offset);
}
