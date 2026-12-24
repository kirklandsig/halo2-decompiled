#ifndef HAVOK_CONVEX_SEARCH_H
#define HAVOK_CONVEX_SEARCH_H
// Havok (third-party physics library): the search for the closest points of
// two convex shapes, run from a pair's search state, with its working state
// kept on the caller's stack.
#include <xmmintrin.h>

class c_havok_pair_support_shape;
struct c_query_transform;
struct s_havok_convex_search_state;

// the closest point found, its distance in the fourth lane
struct s_havok_convex_search_result
{
	__m128 point;
};

class __declspec(align(16)) c_havok_convex_feature_search
{
public:
	char unknown0[0xc];
	bool skips_penetration_search;
	// Retail 0x30348e stores movaps [ecx+0x160], xmm1: bytes 0x160..0x16f.
	char unknownd[0x170 - 0xd];

	// a status: nonzero passes the pair on without testing the distance
	int havok_convex_find_closest_features(c_havok_pair_support_shape const *first, c_havok_pair_support_shape const *second, c_query_transform const *transform, s_havok_convex_search_state *state, s_havok_convex_search_result *closest);
	int havok_convex_find_penetration_features(c_havok_pair_support_shape const *first, c_havok_pair_support_shape const *second, c_query_transform const *transform, s_havok_convex_search_state *state);
};

typedef char assert_search_size[(sizeof(c_havok_convex_feature_search) == 0x170) ? 1 : -1];
#endif
