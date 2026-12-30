/* port/checks/undefined.c: the undefined-behaviour checker of a Windows program (states.py --checked --windows,
   and menus.py --windows).

   The compiler comes with the checker's library for the host's programs, and with none for a 32-bit Windows one. In its
   smallest form the checker needs no library: the compiler calls a function for each kind of finding and tells it
   nothing, so all that is known is the place of the call. Those functions are here. Each place is written once, a line
   with its kind and its address, to the file that HALO2_PORT_CHECKS_REPORTS names (unset: the standard error), and the
   program goes on. reports.py finds the function at each address in the program's map.

   And there is one look at the memory that the port's own files take from the C library: host/states.cpp asks after each
   tick whether something was written past the end of a block. Under Wine with its heap's warnings on (WINEDEBUG=warn+heap)
   each block has marked bytes after it, and Wine's own line names the block.

   test_minimal in command_test.py builds this file into a Linux program. The branch without _WIN32 is for that.

   In a program built without PORT_CHECKS_MINIMAL this file is empty. */

#ifndef PORT_CHECKS_MINIMAL

typedef int port_checks_no_minimal_checker;

#else

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#ifdef _WIN32
int __cdecl _open(const char *path, int flags, ...);
int __cdecl _write(int file, const void *data, unsigned int size);
int __cdecl _close(int file);
int __cdecl _heapchk(void);
#define port_checks_open_end(path) _open(path, 0x1 | 0x8 | 0x100, 0600)	/* write only, at the end, made if it is not there */
#define port_checks_put _write
#define port_checks_shut _close
#else
#include <fcntl.h>
#include <unistd.h>
#define port_checks_open_end(path) open(path, O_WRONLY | O_APPEND | O_CREAT, 0600)
#define port_checks_put write
#define port_checks_shut close
#endif

#define UNCHECKED __attribute__((no_sanitize("undefined"), noinline))

enum { PORT_CHECKS_MOST = 1024 };
static uintptr_t port_checks_seen[PORT_CHECKS_MOST];
static int port_checks_count;
static volatile int port_checks_held;

/* Notes a place and returns 1 the first time it comes, and 0 after that. A full table takes no more: a new place then
   gives 0 too, and is not reported. */
UNCHECKED static int port_checks_new_place(uintptr_t place)
{
	int i, is_new;
	while (__sync_lock_test_and_set(&port_checks_held, 1))
		__asm__ __volatile__("pause");
	for (i = 0; i < port_checks_count && port_checks_seen[i] != place; i++)
		;
	is_new = i == port_checks_count && i < PORT_CHECKS_MOST;
	if (is_new)
		port_checks_seen[port_checks_count++] = place;
	__sync_lock_release(&port_checks_held);
	return is_new;
}

UNCHECKED static void port_checks_finding(const char *kind, void *place)
{
	const char *path = getenv("HALO2_PORT_CHECKS_REPORTS");
	char line[64];
	int file, size;
	if (!port_checks_new_place((uintptr_t)place))
		return;
	size = snprintf(line, sizeof(line), "%s at 0x%lx\n", kind, (unsigned long)(uintptr_t)place);
	file = path && *path ? port_checks_open_end(path) : 2;
	if (file < 0)
		file = 2;
	if (port_checks_put(file, line, size) < 0) {
		/* nothing left to say it on */
	}
	if (file != 2)
		port_checks_shut(file);
}

/* what the compiler calls, by the names it has for them; the kinds are run.py's */
#define FINDING(name, kind) \
	UNCHECKED void __ubsan_handle_##name##_minimal(void) { port_checks_finding(kind, __builtin_return_address(0)); }
FINDING(shift_out_of_bounds, "shift")
FINDING(add_overflow, "overflow")
FINDING(sub_overflow, "overflow")
FINDING(mul_overflow, "overflow")
FINDING(negate_overflow, "overflow")
FINDING(divrem_overflow, "divide")
FINDING(type_mismatch, "null")
FINDING(out_of_bounds, "bounds")
FINDING(load_invalid_value, "bool")

void port_checks_heap(void);
UNCHECKED void port_checks_heap(void)
{
#ifdef _WIN32
	int found = _heapchk();
	if (found != -1 && found != -2)		/* neither an empty heap nor a whole one */
		port_checks_finding("heap", __builtin_return_address(0));
#endif
}

#endif
