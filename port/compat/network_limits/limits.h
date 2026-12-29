/* What the tests of network_limits, file_limits and level_limits share. Their data says that more follows than there is
   room for, or ends too early. A block from memory_before_a_wall ends at a page that nobody may touch, so a game
   function that goes past it stops the program. */

#include "../console_results/check.h"

extern "C" void *__cdecl limit_memory_before_a_wall(unsigned int size) PORT_C_LABEL("limit_memory_before_a_wall");
/* Gives a cleared block of whole pages at this address, or 0 if the system cannot give it. */
extern "C" void *__cdecl limit_memory_at(unsigned int address, unsigned int size) PORT_C_LABEL("limit_memory_at");
extern "C" void __cdecl limit_flush(void) PORT_C_LABEL("limit_flush");

/* Limits how many seconds of CPU time the program can use. Without the port's code, a game loop can run
   forever. On Windows this call does nothing. Under Wine the caller handles the timeout. */
extern "C" void __cdecl limit_seconds(unsigned int seconds) PORT_C_LABEL("limit_seconds");

/* A cleared block of memory whose last byte is the last one that may be touched. */
static unsigned char *memory_before_a_wall(unsigned long size)
{
	return (unsigned char *)limit_memory_before_a_wall(size);
}

/* Reports a check with port_check (console_results/check.h) and flushes the line, so that it is out before the next check
   may stop the program. */
static void limit_check(bool right, char const *what)
{
	port_check(right, what);
	limit_flush();
}
