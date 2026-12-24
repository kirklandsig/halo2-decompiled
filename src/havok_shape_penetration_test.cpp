// @flags /O2 /GL-
// Havok (third-party physics library): running a penetration query between
// two shapes, timed.
#include <xmmintrin.h>
#include "timer_mark_2ebc80.h"

struct s_havok_penetration_transform
{
	__m128 rows[4];
};

class c_havok_convex_penetration_query
{
public:
	s_havok_penetration_transform transform;
	long field_40;
	long field_44;
	long field_48;
	long field_4c;
	long field_50;

	long havok_convex_query_penetration(long arg_0);
};

// Runs a timed penetration search on two shapes from a supplied simplex and returns its status.
// @retail 0x30a6b0
long __cdecl havok_shapes_compute_penetration(long arg_0, long arg_1, s_havok_penetration_transform const *transform, long arg_3, long arg_4, long arg_5)
{
	timer_add_2ebc80("TtPenetration");
	c_havok_convex_penetration_query query;
	query.transform.rows[0] = transform->rows[0];
	query.transform.rows[1] = transform->rows[1];
	query.transform.rows[2] = transform->rows[2];
	query.transform.rows[3] = transform->rows[3];
	query.field_40 = arg_0;
	query.field_44 = arg_1;
	query.field_48 = arg_3;
	query.field_4c = 0;
	query.field_50 = arg_4;
	long const result = query.havok_convex_query_penetration(arg_5);
	timer_add_2ebc80("Et");
	return result;
}
