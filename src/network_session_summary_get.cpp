// @flags /O2 /Ob1 /Gr
/* UNKNOWN_05B080.CPP: a session getter that 0x71730 calls. It is in a file of its own for /Ob1: at that call the
   compiler's inlining cost is 64, retail's limit, and tools/build.py's limit of 71 would expand it. */

#include "unknown_11c920.h"
#include "unknown_059ad0.h"

// @retail 0x5b080
byte *c_class_58d20::get_data_4a00()
{
	byte *result = 0;

	if (state > 2 && state <= 8)
	{
		if (flag49fd)
		{
			result = data4a00;
		}
	}

	return result;
}
