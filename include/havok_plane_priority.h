#ifndef HAVOK_PLANE_PRIORITY_H
#define HAVOK_PLANE_PRIORITY_H
// Havok: the flag 0x3037a0 takes for whether the triangle's own plane is
// tested first. Retail passes it as a small object built at the call (its
// callers construct it in place), not as a plain bool.
struct s_havok_triangle_plane_priority
{
	s_havok_triangle_plane_priority(bool value_) : value(value_) {}
	s_havok_triangle_plane_priority(s_havok_triangle_plane_priority const &other) : value(other.value) {}
	bool value;
};
#endif
