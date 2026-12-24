// @flags /O2 /GL- /Ob1
// Havok reads wall clock time in seconds from the C runtime.

#include <time.h>

// @retail 0x3724f0
long __cdecl havok_get_current_time()
{
	return time(0);
}
