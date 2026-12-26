/* The segment and triangle test can try the triangle's own plane before testing other directions. */

#ifndef HAVOK_PLANE_PRIORITY_H
#define HAVOK_PLANE_PRIORITY_H

/* Callers construct the wrapper in place to match the original code. */
struct s_havok_triangle_plane_priority
{
	s_havok_triangle_plane_priority(bool test_plane_first) : value(test_plane_first) {}
	s_havok_triangle_plane_priority(s_havok_triangle_plane_priority const &other) : value(other.value) {}
	bool value;
};

#endif
