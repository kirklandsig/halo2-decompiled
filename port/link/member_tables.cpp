/* port/link/member_tables.cpp: the game objects whose tables of virtual
   functions the game source builds by hand, for a link whose member call
   is not Microsoft's.

   The game source builds a few objects by hand: a global holds a pointer
   to a table of plain functions, and the game calls through it as through
   a class object's table of virtual functions. With Microsoft's member
   call (the console's compiler, and the port's) that works: the caller
   passes the object in ECX and the function takes its arguments off the
   stack itself, so a standard-call function with the member's parameters
   can fill a slot. A compiler that follows the host's rules (GCC, clang's
   linux target) passes the object as the first argument on the stack, and
   the caller takes the arguments off: the standard-call function then
   reads the object where it expects its first argument and takes off 4
   bytes that the caller takes off again.

   For such a link each object below takes the place of the game's: the
   same name and the same type, pointing at a table of this file's whose
   entries take a member call as the host's compiler makes it (a C call
   with the object first) and pass it on through the game's own table,
   with the convention that table declares. Nothing here names one of the
   game's functions: an entry calls whatever the game's table holds.

   port/link.py compiles this file with PORT_LINK_MEMBER_TABLES defined in
   a Linux-named link only (GCC, clang's linux target; --no-member-tables
   leaves it out); otherwise the file is empty, and the port's compiler
   never needs it. PORT_LINK_REPLACES(name) marks each object that takes a
   game object's place: link.py reads the marks from this file's object
   and makes the game file's own definition of that name a weak one in the
   link's copy of its object, so the linker keeps the definition here for
   every reference, the game file's own too (replaced.tsv lists each one
   and what the image kept). The game source is not changed.

   Built as a game file is (port/link.py builds port/link/*.cpp with the
   game's own command), so the declarations below are read as the game's
   files read them. Each table and object is a constant the compiler lays
   out, with no start-up code. */

#ifdef PORT_LINK_MEMBER_TABLES

#include "data_array.h"

/* The mark: a one-byte constant named after the object replaced. */
#define PORT_LINK_REPLACES(name) \
	extern "C" { extern const char port_link_replaces_##name; const char port_link_replaces_##name = 1; }

/* The memory callbacks, retail 0x453300 (src/string_format_and_virtual_memory.cpp:62-76,
   whose declaration this repeats): four standard calls. The game's two
   allocator objects point into it, and the game calls each as a
   c_data_allocator (include/data_array.h: allocate, then deallocate):
   g_virtual_memory_allocator (behind g_memory_virtual_allocator) at the third entry, g_null_memory_allocator (behind
   g_memory_noop_allocator) at the first. */
struct s_memory_callbacks
{
	long (__stdcall *function0)(long);
	void (__stdcall *function1)(dword);
	void *(__stdcall *allocate)(void *);
	void (__stdcall *free)(void *);
};

extern const s_memory_callbacks g_virtual_memory_callback_table;

/* the two members the entries stand for, with these parameters (a change
   of the class in the game source stops this file from compiling) */
typedef char port_link_check_allocate[
	sizeof(static_cast<void *(c_data_allocator::*)(long)>(&c_data_allocator::allocate)) ? 1 : -1];
typedef char port_link_check_deallocate[
	sizeof(static_cast<void (c_data_allocator::*)(void *)>(&c_data_allocator::deallocate)) ? 1 : -1];

/* g_virtual_memory_allocator: allocate and deallocate are the table's third and fourth
   entries */
static void * __cdecl port_link_479860_allocate(c_data_allocator *object, long size)
{
	(void)object;
	return g_virtual_memory_callback_table.allocate((void *)size);
}

static void __cdecl port_link_479860_deallocate(c_data_allocator *object, void *block)
{
	(void)object;
	g_virtual_memory_callback_table.free(block);
}

static const void *const port_link_table_479860[2] =
{
	(const void *)port_link_479860_allocate,
	(const void *)port_link_479860_deallocate,
};

PORT_LINK_REPLACES(g_virtual_memory_allocator)
const void *g_virtual_memory_allocator = (const void *)port_link_table_479860;

/* g_null_memory_allocator: allocate and deallocate are the table's first and second
   entries */
static void * __cdecl port_link_479864_allocate(c_data_allocator *object, long size)
{
	(void)object;
	return (void *)g_virtual_memory_callback_table.function0(size);
}

static void __cdecl port_link_479864_deallocate(c_data_allocator *object, void *block)
{
	(void)object;
	g_virtual_memory_callback_table.function1((dword)block);
}

static const void *const port_link_table_479864[2] =
{
	(const void *)port_link_479864_allocate,
	(const void *)port_link_479864_deallocate,
};

PORT_LINK_REPLACES(g_null_memory_allocator)
const void *g_null_memory_allocator = (const void *)port_link_table_479864;

#endif
