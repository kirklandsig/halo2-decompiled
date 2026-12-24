// The flag tells havok_convex_reduce_segment_triangle whether to test the triangle's own plane first.
// Callers construct the wrapper in place to match the original code.
#ifndef HAVOK_PLANE_PRIORITY_H
#define HAVOK_PLANE_PRIORITY_H
struct s_havok_triangle_plane_priority
{
	s_havok_triangle_plane_priority(bool value_) : value(value_) {}
	s_havok_triangle_plane_priority(s_havok_triangle_plane_priority const &other) : value(other.value) {}
	bool value;
};
#endif
