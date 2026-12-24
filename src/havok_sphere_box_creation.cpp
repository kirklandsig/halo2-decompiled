// @flags /O2 /GL-
// Havok (third-party physics library): creation functions for small objects
// holding a value (their fourth argument) and a 16-bit index that starts at
// -1.
#include "sphere_box_pair.h"

// @retail 0x2f1b20
indexed_2f1b20 *__cdecl function_2f1b20(long arg_0, long arg_1, long arg_2, long value)
{
	return new indexed_2f1b20(value);
}

// @retail 0x2f1b50
indexed_2f1b50 *__cdecl function_2f1b50(long arg_0, long arg_1, long arg_2, long value)
{
	return new indexed_2f1b50(value);
}
