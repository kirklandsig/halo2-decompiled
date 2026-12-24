// @flags /O2 /GL- /Ob1
// Return the current C-library time without requesting a second output.
#include <time.h>

// Returns the current wall clock time in seconds.
// @retail 0x3724f0
long __cdecl havok_get_current_time()
{
	return time(0);
}
