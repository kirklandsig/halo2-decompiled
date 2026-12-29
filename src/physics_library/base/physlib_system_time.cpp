// @flags /O2 /GL- /Ob1
// The physics library reads wall clock time in seconds from the C runtime.

#include <time.h>

// @retail 0x3724f0
long __cdecl physlib_get_current_time()
{
	return time(0);
}
