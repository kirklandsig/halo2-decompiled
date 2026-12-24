// Each 128-byte entry links a contact candidate to its child shape and collision agent.
// The convex welder compares surfaces in the container's local coordinates to find hidden contacts.
#ifndef HAVOK_WELD_ENTRY_H
#define HAVOK_WELD_ENTRY_H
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
	// A part can have a contact even when the welder excludes it from culling.
	bool is_weldable;
	bool has_contact;

	s_havok_weld_entry_block(s_havok_weld_entry_block const &other);
};

#endif
