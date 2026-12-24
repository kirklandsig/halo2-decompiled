#ifndef HAVOK_WELD_ENTRY_H
#define HAVOK_WELD_ENTRY_H
// Havok (third-party physics library): a block of vectors, words and two
// flags.
#include <xmmintrin.h>

struct s_havok_weld_entry_block
{
	__m128 local_normal;
	__m128 point_a;
	long separation;
	long fraction;
	__m128 point_b;
	__m128 world_normal;
	__m128 surface_point;
	__m128 surface_direction;
	long agent;
	long child_geometry;
	long shape_key;
	bool is_weldable;
	bool has_contact;

	s_havok_weld_entry_block(s_havok_weld_entry_block const &other);
};

#endif
