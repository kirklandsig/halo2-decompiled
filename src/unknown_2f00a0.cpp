// @flags /O2 /GL-
// Havok (third-party physics library): creation functions for small objects
// holding a value (their fourth argument) and a 16-bit index that starts at
// -1.
#include "reference_counted_2d88a0.h"

#include "sphere_capsule_pair.h"

// @retail 0x2f00a0
indexed_2f00a0 *__cdecl function_2f00a0(long arg_0, long arg_1, long arg_2, long value)
{
	return new indexed_2f00a0(value);
}

// @retail 0x2f00d0
indexed_2f00d0 *__cdecl function_2f00d0(long arg_0, long arg_1, long arg_2, long value)
{
	return new indexed_2f00d0(value);
}
