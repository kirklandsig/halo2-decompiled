/* port/runtime/host_memory.h: memory for the port's host code, as plain
   C calls: one block seen at two fixed addresses (described here), the
   runtime's word that part of the game's memory has a new user, and
   memory that instructions written at run time can run in (each at its
   declaration below).

   One block at two addresses. The console
   shows its memory at more than one address: the game reads a resource's
   memory at its physical address | 0x80000000 and locked bits at
   | 0xf0000000 (port/graphics/graphics_memory.c lists the callers), so the
   port's graphics memory must be one block that both addresses show:
   what is written through one view reads back through the other.

   On Linux the block is an in-memory file mapped twice. On Windows it is
   a block of the page file's memory with two views, and Windows places a
   view only at a multiple of 64 KB: the block then starts at the 64 KB
   boundary at or below the first address, so the views begin that much
   lower (0x5000 bytes for the graphics memory's 0x83145000 and
   0xf3145000), and the two addresses must sit at the same place in their
   64 KB units. The runtime's own reservation of the game's physical
   memory (0x80061000 to 0x83145000, memory.c) ends inside that unit; the
   block then takes the reservation's last part over, and the game's last
   0x5000 bytes of physical memory are the block's first ones. That needs
   the block mapped before the game asks for its physical memory, as a
   start-up function does.

   C calling convention on both sides and no platform type, so host code
   and a game object can include it alike. */
#ifndef PORT_HOST_MEMORY_H
#define PORT_HOST_MEMORY_H

#include "host_paths.h" /* PORT_HOST_CALL, size_t */

#ifdef __cplusplus
extern "C" {
#endif

/* The fixed places: every range the port needs at an address of its own.
   The game's code has the addresses in it, so nothing can move them:

   place                     Linux                     Windows
   the game's memory         0x80061000 - 0x83145000   0x80060000 - 0x83140000
   the graphics memory       0x83145000 - 0x84000000   0x83140000 - 0x84000000
   its second view           0xf3145000 - 0xf4000000   0xf3140000 - 0xf4000000

   (on Windows the game's last 0x5000 bytes are in the second row). Nothing
   else of the port asks for an address. The runtime holds all three from
   the program's start, as reservations with nothing behind them, until the
   calls below and the game's own ask for them. Where something of the host
   sits in one already the program starts itself again until none does
   (memory.c, places_windows.c). A program that lacks one all the same goes
   on without it, until port_host_map_twin is asked for it, which says what
   sits there; the game's call for its memory then ends the program with
   status 2. */
struct port_host_place
{
	void *start;
	size_t length;
	const char *what;
	int held; /* 1 when the program has it, held or in use */
};
/* the list, and its length in *count */
const struct port_host_place *PORT_HOST_CALL port_host_places(int *count);
/* how many times the program started itself again before this start to get
   its places, 0 as a rule; in *holder (NULL: not wanted) what sat in the
   way the first time, in words, "" when nothing did */
int PORT_HOST_CALL port_host_places_again(const char **holder);
/* what sits in a range now, in words that name a library or a file without
   its folder ("the library NAME sits there") */
void PORT_HOST_CALL port_host_place_holder(const void *start, size_t length, char *words, size_t size);

/* what port_host_map_twin returns when an address it needs is in use */
#define PORT_HOST_TWIN_TAKEN 1

/* Maps one block of length bytes, zero-filled, readable and writable, at
   first and at second; second may be NULL for one view only. Both
   addresses are multiples of the page (4 KB), and the views must not
   overlap. Returns 0 when both views are in place;
   PORT_HOST_TWIN_TAKEN when something already sits in either view's
   range (on Windows also between the 64 KB boundary and the address),
   with nothing mapped (the program has started again by then where that
   helps, above; for a second view a line on the standard error says what
   sits there); -1 with
   errno set otherwise (EINVAL for the arguments, among them two addresses
   at different places in their 64 KB units on Windows). Thread-safe. */
int PORT_HOST_CALL port_host_map_twin(void *first, void *second, size_t length);

/* Takes the views away (the same arguments as the map); the runtime holds
   their places again. On Windows, when
   the block holds the end of the game's physical memory (above), the
   reservation of that part comes back; while the game's memory is
   allocated there the call refuses: -1 with errno EBUSY, nothing changed.
   0, or -1 with errno set. */
int PORT_HOST_CALL port_host_unmap_twin(void *first, void *second, size_t length);

/* The game's word that part of its physical memory has a new user. The
   game calls XPhysicalProtect right after it hands memory on:
   - the texture cache's lend of a block (texture_cache_borrow_memory,
     texture_cache_bitmaps.cpp: PAGE_READWRITE) and its taking back
     (texture_cache_take_back_block: PAGE_READWRITE | PAGE_WRITECOMBINE), and a render
     surface made in a block the cache lent (render_target_create_temporary,
     render_targets.cpp, and the surface above it there: PAGE_READWRITE |
     PAGE_WRITECOMBINE);
   - a block of a map's physical memory (physical_memory_malloc_low,
     map_tags_and_load_progress.cpp and physical_memory_stages.h: the protection its caller
     names);
   - the game state's memory (game_state_lifecycle.cpp, game_state_module_callbacks.cpp:
     PAGE_READWRITE, its last 0x40000 bytes PAGE_READWRITE |
     PAGE_WRITECOMBINE);
   - the movie player's memory (movie_player.cpp): its whole block
     PAGE_READONLY when a movie starts, each part it takes PAGE_READWRITE,
     the frame texture's pixels PAGE_READWRITE | PAGE_WRITECOMBINE.
   Host code that keeps a copy of the game's memory of its own, such as
   the graphics backend's images of render targets, gives the runtime a
   call with port_host_physical_protect_call, to drop its copies over the
   range: the memory's new user writes it next, and a copy written back
   later would overwrite that. Once the pages' protection has changed, the
   runtime's XPhysicalProtect (memory.c) makes the call with the pages
   (the game's addresses, physical address | 0x80000000, the range rounded
   out to whole pages) and the game's PAGE_ word as it passed it; not when
   the protection could not be changed. The call is made on the game's
   thread that called XPhysicalProtect, with no runtime lock held. One
   call at a time: each port_host_physical_protect_call replaces the one
   before, and NULL (the start) is none. Thread-safe; the same on
   Windows. */
typedef void (PORT_HOST_CALL *port_host_physical_protected)(void *address, size_t length, unsigned long protection);
void PORT_HOST_CALL port_host_physical_protect_call(port_host_physical_protected call);

/* Memory for instructions the port's host code writes while the program
   runs. The graphics folder writes a draw's colour steps and a vertex
   program's steps as the host's own instructions; it asked Linux for the
   memory itself, so only the Linux image ran them.
   This call gives the same memory on both hosts.

   port_host_code_memory gives length bytes, rounded up to whole host
   pages, zero-filled, that the program may read, write and run, all three
   at once for as long as the block lives: a thread may write new
   instructions into one part while other threads run those written
   before, in another part of the same page. The host chooses the address
   (a page boundary; on Windows a 64 KB boundary); it is never inside the
   range the runtime holds for the game's physical memory. On Linux the
   block is a private mapping, and name, a short label (under 80
   characters, with no backslash, backquote, dollar sign or square
   bracket), is what the process's map shows for it, "[anon:NAME]", where
   the kernel keeps names for such mappings (a profile then tells this
   code from the rest); NULL or "" for none. On Windows it is an
   allocation of the process's own pages, which have no names there; the
   runtime keeps the name on both hosts (port_host_code_memory_name). At
   most 32 blocks at a time.

   NULL with errno set when there is none: EINVAL for a length of 0,
   ENOMEM when the host has no memory or the 32 blocks are out, and on
   Linux the host's own error when its rules forbid memory that is
   writable and runnable at once (EACCES or EPERM, by the rule). A caller
   then goes on without written code.

   On x86 nothing has to be said between writing instructions
   and running them, as long as no thread is running the bytes being
   written. What differs between the hosts is the caller's own code, not
   the memory: C code of the Linux image calls a function with the stack
   on a 16-byte boundary, that of the Windows image with it on a 4-byte
   one, so written code that keeps 16-byte values on the stack aligns it
   itself.

   port_host_code_pages gives such a block, of the same 32, whose pages
   are never writable and runnable at once: all of it may be written and
   none of it run, until port_host_code_pages_run says of a part that it
   is written (run not 0: it may be run and read, not written), and back
   (run 0). On ARM64 making code runnable also clears the instruction
   cache for the written bytes. The call covers every page touched, so no
   thread may run code in a page that is made writable. For code written
   once and run often this is the call to use: a virus scanner takes
   memory that can be written and run at once for a sign of a program that
   unpacks itself, and some systems refuse it. A change costs 10 to 30
   millionths of a second while other threads run, so code written anew
   for each draw uses the first call. port_host_code_pages_run: 0, or -1
   with errno (EINVAL for a part outside a block of this kind).

   port_host_code_memory_free takes a whole block away, by the address
   the first call gave; no thread may be running code in it. 0, or -1
   with errno EINVAL for an address that is not a block's start (or one
   freed already). Every call here is thread-safe.

   port_host_code_memory_name says which block an address is in: the
   block's name ("" when it was given none, its first 79 characters when
   longer), with the address's offset in the block in *offset (NULL: not
   wanted), or NULL for an address in no block. It takes no lock and
   allocates nothing, so the report of a crash inside written code, whose
   address is in no image's map, can call it on the thread that crashed
   (the Windows start-up's does; windows/start.c). The text stays the
   runtime's, and holds until the block is freed. */
void *PORT_HOST_CALL port_host_code_memory(size_t length, const char *name);
void *PORT_HOST_CALL port_host_code_pages(size_t length, const char *name);
int PORT_HOST_CALL port_host_code_pages_run(void *at, size_t length, int run);
int PORT_HOST_CALL port_host_code_memory_free(void *address);
const char *PORT_HOST_CALL port_host_code_memory_name(const void *address, size_t *offset);

#ifdef __cplusplus
}
#endif

#endif
