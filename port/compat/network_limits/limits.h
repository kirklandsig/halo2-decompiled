/* What the tests of this folder share. A message in them says that more follows than there is room for.
   The room ends at a page that nobody may touch, so a game function that goes past it stops the program. */

#include "../console_results/check.h"

extern "C" void *__cdecl mmap(void *, unsigned long, int, int, int, long);
extern "C" int __cdecl mprotect(void *, unsigned long, int);
extern "C" int __cdecl limit_flush(void *) __asm__("fflush");

/* What memcpy is called in the port's program. */
extern "C" void *__cdecl limit_memcpy(void *to, void const *from, unsigned int count) __asm__("port_memcpy");
extern "C" void *__cdecl limit_memcpy(void *to, void const *from, unsigned int count)
{
	for (unsigned int i = 0; i < count; i++)
		((char *)to)[i] = ((char const *)from)[i];
	return to;
}

#define PAGE_BYTES 4096
#define READ_AND_WRITE 3
#define PRIVATE_AND_EMPTY 0x22

/* A cleared block of memory whose last byte is the last one that may be touched. */
static unsigned char *memory_before_a_wall(unsigned long size)
{
	unsigned long pages = (size + PAGE_BYTES - 1) / PAGE_BYTES * PAGE_BYTES;
	unsigned char *block = (unsigned char *)mmap(0, pages + PAGE_BYTES, READ_AND_WRITE, PRIVATE_AND_EMPTY, -1, 0);

	mprotect(block + pages, PAGE_BYTES, 0);
	return block + pages - size;
}

/* port_check, and the line is out before the next check may stop the program. */
static void limit_check(bool right, char const *what)
{
	port_check(right, what);
	limit_flush(0);
}
