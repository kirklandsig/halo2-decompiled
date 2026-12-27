/* Give the network, file and level limit tests a protected page after each buffer,
   a way to flush reports before a fault and a CPU time limit on Linux. */
#ifdef _WIN32
__declspec(dllimport) void *__stdcall VirtualAlloc(void *address, unsigned long size, unsigned long kind, unsigned long access);
__declspec(dllimport) int __stdcall VirtualProtect(void *address, unsigned long size, unsigned long access, unsigned long *before);
#else
#define _GNU_SOURCE
#include <stdint.h>
#include <sys/mman.h>
#include <sys/time.h>
#endif
int fflush(void *stream); /* the C library's; 0: every stream */

enum { limit_page = 4096, limit_first_address = 0x60000000, limit_alignment = 64 * 1024 };

/* Round a byte count up to a multiple of alignment. */
static unsigned limit_round_up(unsigned size, unsigned alignment)
{
	return (size + alignment - 1) / alignment * alignment;
}

/* A cleared block of memory whose last byte is the last one that may be touched. The game's addresses have four bytes. */
void *limit_memory_before_a_wall(unsigned size)
{
	const unsigned rounded_bytes = limit_round_up(size, limit_page);
#ifdef _WIN32
	unsigned long before;
	char *block = VirtualAlloc(0, rounded_bytes + limit_page, 0x3000 /* reserved and there */, 4 /* read and write */);
	VirtualProtect(block + rounded_bytes, limit_page, 1 /* nothing */, &before);
#else
	static uintptr_t at = limit_first_address;
	char *block = mmap((void *)at, rounded_bytes + limit_page, PROT_READ | PROT_WRITE,
	                   MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0);
	/* Leave room for the protected page after the data. */
	at += limit_round_up(rounded_bytes, limit_alignment) + limit_alignment;
	mprotect(block + rounded_bytes, limit_page, PROT_NONE);
#endif
	return block + rounded_bytes - size;
}

/* Flush all output streams so the test results are visible even if the next check stops the program. */
void limit_flush(void)
{
	fflush(0);
}

/* On Linux, stop the program after it uses the given number of seconds of user CPU time.
   This catches an endless loop. Time spent waiting for a busy PC does not count.
   On Windows this function does nothing. The caller sets the time limit under Wine. */
void limit_seconds(unsigned seconds)
{
#ifndef _WIN32
	struct itimerval when = {{0, 0}, {seconds, 0}};
	setitimer(ITIMER_VIRTUAL, &when, 0);
#else
	(void)seconds;
#endif
}
