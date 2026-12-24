// @flags /O2 /GL-
// Havok (third-party physics library): running a penetration query between
// two shapes, timed.
#include <xmmintrin.h>
#include "havok_timer_marks.h"

struct s_havok_penetration_transform
{
	__m128 rows[4];
};

class c_havok_convex_penetration_query
{
public:
	s_havok_penetration_transform transform;
	long first;
	long second;
	long simplex;
	long attempts;
	long differences;

	long havok_convex_query_penetration(long arg_0);
};

// Runs a timed penetration search on two shapes from a supplied simplex and returns its status.
// @retail 0x30a6b0
long __cdecl havok_shapes_compute_penetration(long arg_0, long arg_1, s_havok_penetration_transform const *transform, long arg_3, long arg_4, long arg_5)
{
	havok_timer_try_append("TtPenetration");
	c_havok_convex_penetration_query query;
	query.transform.rows[0] = transform->rows[0];
	query.transform.rows[1] = transform->rows[1];
	query.transform.rows[2] = transform->rows[2];
	query.transform.rows[3] = transform->rows[3];
	query.first = arg_0;
	query.second = arg_1;
	query.simplex = arg_3;
	query.attempts = 0;
	query.differences = arg_4;
	long const result = query.havok_convex_query_penetration(arg_5);
	havok_timer_try_append("Et");
	return result;
}
