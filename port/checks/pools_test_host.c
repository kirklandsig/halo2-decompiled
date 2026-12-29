/* port/checks/pools_test_host.c: the host's side of the small program of
   pools_test.py: its main, the memory that stands for the game state, a
   piece of the console's memory, and the console's page calls. At the end is
   what the game's files ask of the port besides: a copy, the time, and the
   compiler's stack probe.

       pools_test CASE

   runs one case of pools_test.cpp and prints its result. The exit status is
   3 when the result is below 0 (the case could not be played), 2 when no case
   is named, else 0. What the checkers found is in their own reports. */

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

long port_checks_test_case(const char *name);

#define STATE_SIZE 0x2000

/* the state as the game's is: memory the checker takes for in use, all of it */
static char state[STATE_SIZE] __attribute__((aligned(16))), copy[STATE_SIZE];

char *port_checks_test_state(long *size)
{
	if (size)
		*size = STATE_SIZE;
	return state;
}

/* all of the state copied, as a save does, and put back, as a load does */
void port_checks_test_keep(void)
{
	memcpy(copy, state, STATE_SIZE);
}

void port_checks_test_restore(void)
{
	memcpy(state, copy, STATE_SIZE);
}

void *port_checks_test_block(long size)
{
	return malloc(size);
}

void port_checks_test_block_free(void *block)
{
	free(block);
}

/* a piece of the console's memory, at an address the game's own lies at */
#define CONSOLE_PLACE 0x80200000u
#define CONSOLE_SIZE 0x10000

char *port_checks_test_console(long *size)
{
	static char *piece;
	if (!piece)
		piece = mmap((void *)CONSOLE_PLACE, CONSOLE_SIZE, PROT_READ | PROT_WRITE,
			MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
	if (size)
		*size = CONSOLE_SIZE;
	return piece == MAP_FAILED ? NULL : piece;
}

/* the console's page calls under the names the game's objects call them
   by. The page allocator here has four blocks of one size and gives the
   lowest free one, so a block given back and taken again is the same
   memory, as a test of stale marks needs. XPhysicalProtect
   (port_checks_test_new_owner) does nothing here: checks.c stands in
   front of it and takes each call as word that the piece has a new
   owner */
#define PAGE_BLOCKS 4
#define PAGE_BLOCK_SIZE 0x4000
static char page_blocks[PAGE_BLOCKS][PAGE_BLOCK_SIZE] __attribute__((aligned(4096)));
static int page_block_taken[PAGE_BLOCKS];

void *__attribute__((stdcall)) port_checks_test_pages_new(void *address, unsigned long size, unsigned long type,
	unsigned long protection) __asm__("_VirtualAlloc@16");
int __attribute__((stdcall)) port_checks_test_pages_free(void *address, unsigned long size, unsigned long type)
	__asm__("_VirtualFree@12");
void __attribute__((stdcall)) port_checks_test_new_owner(void *address, unsigned long size, unsigned long protection)
	__asm__("_XPhysicalProtect@12");

void *__attribute__((stdcall)) port_checks_test_pages_new(void *address, unsigned long size, unsigned long type,
	unsigned long protection)
{
	int i;
	(void)type;
	(void)protection;
	for (i = 0; !address && size <= PAGE_BLOCK_SIZE && i < PAGE_BLOCKS; i++)
		if (!page_block_taken[i])
		{
			page_block_taken[i] = 1;
			return page_blocks[i];
		}
	return NULL;
}

int __attribute__((stdcall)) port_checks_test_pages_free(void *address, unsigned long size, unsigned long type)
{
	int i;
	(void)size;
	(void)type;
	for (i = 0; i < PAGE_BLOCKS; i++)
		if (address == page_blocks[i] && page_block_taken[i])
		{
			page_block_taken[i] = 0;
			return 1;
		}
	return 0;
}

void __attribute__((stdcall)) port_checks_test_new_owner(void *address, unsigned long size, unsigned long protection)
{
	(void)address;
	(void)size;
	(void)protection;
}

/* the copy the compiler layer gives the game's files, and the time, which
   the heap's code writes only into headers no heap here has */
void *port_memcpy(void *to, const void *from, size_t size)
{
	return memcpy(to, from, size);
}

unsigned long __attribute__((stdcall)) port_checks_test_ticks(void) __asm__("_GetTickCount@0");
unsigned long __attribute__((stdcall)) port_checks_test_ticks(void)
{
	return 0;
}

/* The stack probe the compiler calls at the start of a game function whose
   frame is over 4 KB (the page manager's allocation has one): the frame's
   size comes in EAX, every page of the new frame is touched from the top
   down, ESP is lowered by the size and every register but EAX is kept.
   The game's link takes it from the port's compiler support; this program
   links none of that, so it has the few lines here. */
#if defined(__i386__) && defined(__ELF__)
__asm__(
	".text\n"
	".globl _chkstk\n"
	".type _chkstk, @function\n"
	"_chkstk:\n"
	"\tpushl %ecx\n"
	"\tleal 8(%esp), %ecx\n"
	"\tsubl %eax, %ecx\n"
	"\tmovl %esp, %eax\n"
	"1:\tsubl $0x1000, %eax\n"
	"\tcmpl %ecx, %eax\n"
	"\tjb 2f\n"
	"\ttestl %eax, (%eax)\n"
	"\tjmp 1b\n"
	"2:\ttestl %eax, (%ecx)\n"
	"\tmovl %esp, %eax\n"
	"\tmovl %ecx, %esp\n"
	"\tmovl (%eax), %ecx\n"
	"\tpushl 4(%eax)\n"
	"\tret\n"
	".size _chkstk, . - _chkstk\n");
#endif

int main(int argc, char **argv)
{
	long result;
	if (argc < 2)
		return 2;
	result = port_checks_test_case(argv[1]);
	printf("case %s: %ld\n", argv[1], result);
	fflush(stdout);
	return result < 0 ? 3 : 0;
}
