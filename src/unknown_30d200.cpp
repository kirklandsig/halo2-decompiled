// @flags /O2 /GL-
// Havok (third-party physics library): three methods that report success
// through their first argument; the other arguments are unused.

#include "query_filter_30d1b0.h"

// @retail 0x30d200
void listeners_30d1b0::function_30d200(bool *result, long arg_1, long arg_2, long arg_3, long arg_4, long arg_5)
{
    *result = true;
}

// @retail 0x30d210
void listeners_30d1b0::function_30d210(bool *result, long arg_1, long arg_2, long arg_3)
{
    *result = true;
}

// @retail 0x30d220
void listeners_30d1b0::function_30d220(bool *result, long arg_1, long arg_2)
{
    *result = true;
}

void listeners_30d1b0::accept_ray(bool *result, long a, long b)
{
	listeners_30d1b0::function_30d220(result, a, b);
}
