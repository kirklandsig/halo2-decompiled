// @flags /O2 /GL-
// Havok (third-party physics library): the constructor of a
// reference-counted object that implements four listener interfaces.
#ifndef QUERY_FILTER_30D1B0_INLINE
#define QUERY_FILTER_30D1B0_INLINE
#include "query_filter_30d1b0.h"

// Accepts every body pair, child shape and ray test when the world has no custom filter.
// @retail 0x30d1b0
inline c_havok_default_collision_filter::c_havok_default_collision_filter()
{
}
#endif
