/* What the tests of network_limits, file_limits and level_limits share. Their data says that more follows than there is
   room for. The room ends at a page that nobody may touch, so a game function that goes past it stops the program. */

#include "../console_results/check.h"

extern "C" void *__cdecl limit_memory_before_a_wall(unsigned int size) PORT_C_LABEL("limit_memory_before_a_wall");
extern "C" void __cdecl limit_flush(void) PORT_C_LABEL("limit_flush");

/* Ends the program after so many seconds of work: where the port's part is missing the game's loop has no end. */
extern "C" void __cdecl limit_seconds(unsigned int seconds) PORT_C_LABEL("limit_seconds");

/* A cleared block of memory whose last byte is the last one that may be touched. */
static unsigned char *memory_before_a_wall(unsigned long size)
{
	return (unsigned char *)limit_memory_before_a_wall(size);
}

/* port_check, and the line is out before the next check may stop the program. */
static void limit_check(bool right, char const *what)
{
	port_check(right, what);
	limit_flush();
}
