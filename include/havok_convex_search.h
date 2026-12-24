// Havok searches for the closest features of two convex shapes using the pair's saved state.
// The caller keeps the search workspace on the stack.

#ifndef HAVOK_CONVEX_SEARCH_H
#define HAVOK_CONVEX_SEARCH_H
#include <xmmintrin.h>

class c_havok_pair_support_shape;
struct c_query_transform;
struct s_havok_convex_search_state;

// The first three lanes hold the unit normal. The fourth holds the signed distance before
// subtracting either shape's radius.
struct s_havok_convex_search_result
{
	__m128 point;
};

class __declspec(align(16)) c_havok_convex_feature_search
{
public:
	char unknown0[0xc];
	bool skips_penetration_search;
	// The instruction at 0x30348e stores a full vector at offsets 0x160 through 0x16f.
	char unknownd[0x170 - 0xd];

	// Overlap tests report the pair on a nonzero status. Contact queries use the result only on zero.
	int havok_convex_find_closest_features(c_havok_pair_support_shape const *first, c_havok_pair_support_shape const *second, c_query_transform const *transform, s_havok_convex_search_state *state, s_havok_convex_search_result *closest);
	int havok_convex_find_penetration_features(c_havok_pair_support_shape const *first, c_havok_pair_support_shape const *second, c_query_transform const *transform, s_havok_convex_search_state *state);
};

typedef char assert_search_size[(sizeof(c_havok_convex_feature_search) == 0x170) ? 1 : -1];
#endif
