/* port/runtime/host_memory.h: memory for the port's host code, as plain C
   calls: the places at fixed addresses, one block seen at two of them, a
   call that tells host code when a part of the game's memory has a new user,
   and memory for instructions written while the program runs.

   C calling convention on both sides and no platform type, so host code
   and a game object can include it alike. */
#ifndef PORT_HOST_MEMORY_H
#define PORT_HOST_MEMORY_H

#include "host_paths.h" /* PORT_HOST_CALL, size_t */

#ifdef __cplusplus
extern "C" {
#endif

/* ---- the fixed places ----

   The game's code has these addresses in it, so nothing can move them:

   place                     Linux (4 KB units)        Windows
   the game's memory         0x80061000 - 0x83145000   0x80060000 - 0x83140000
   the graphics memory       0x83145000 - 0x84000000   0x83140000 - 0x84000000
   its second view           0xf3145000 - 0xf4000000   0xf3140000 - 0xf4000000

   A place begins and ends where the system can begin a mapping: at a page on
   Linux, at a multiple of 64 KB on Windows. So there the game's last 0x5000
   bytes lie in the second place. (With PORT_LOW_IMAGE the unit is 16 KB and
   the last 0x1000 do.) The standalone ARM64 build also asks for
   specific addresses for its heap and thread stacks.

   At startup the runtime tries to reserve all three, with nothing behind
   them, until the calls below and the game's own ask for them. If a place
   is taken, the program may restart a limited number of times (places_linux.c,
   places_windows.c). It can go on without a reservation and try to map
   the memory when asked. If the game cannot get its memory then, the
   program ends with status 2. An app cannot restart and ends at once
   if a reservation fails. */
struct port_host_place
{
	void *start;
	size_t length;
	const char *what; /* what the place is for, in words: "the game's memory" */
	int held; /* 1 when the program has it, held or in use */
};
/* the list, and its length in *count */
const struct port_host_place *PORT_HOST_CALL port_host_places(int *count);
/* Returns the number of restart attempts to get the places, usually 0.
   On Windows this includes children that never run. In *holder (NULL:
   not wanted) it gives what sat in the way the first time, in words,
   "" when no description was recorded. */
int PORT_HOST_CALL port_host_places_again(const char **holder);
/* what sits in a range now, in words that name a library or file
   without its folder when known ("the library NAME sits there") */
void PORT_HOST_CALL port_host_place_holder(const void *start, size_t length, char *words, size_t size);

/* ---- one block at two addresses ----

   The console shows its memory at more than one address. The game reads a
   graphics resource at its physical address | 0x80000000 and locked bits at
   | 0xf0000000 (port/graphics/graphics_memory.c lists the callers). So the
   port's graphics memory is one block that both addresses show: what is
   written at one is read back at the other.

   On Linux the block is a file in memory mapped twice. On Windows it is
   part of the page file's memory with two views. Each view starts on a
   mapping boundary, every 64 KB on Windows, 16 KB with PORT_LOW_IMAGE and 4 KB
   on other Linux builds. The two addresses must have the same offset
   from the boundary below them. The block includes that many extra bytes
   at the front. For graphics memory these are the game's last 0x5000
   bytes on Windows and 0x1000 bytes with PORT_LOW_IMAGE. When the two share
   memory, a startup function must map the block before the game asks for
   its own memory. Any thread may make the two calls. */

/* what port_host_map_twin returns when an address it needs is in use */
#define PORT_HOST_TWIN_TAKEN 1

/* On Linux and Windows, map one zero-filled block of length bytes for
   reading and writing at first and second. Pass NULL for second to get
   one view. Both addresses must be multiples of 4 KB. The views must
   not overlap.

   On the Mac, window.c sets up the two views at startup and leaves
   them in place. Both mapping and unmapping return 0 without changing
   the views.

   On Linux and Windows the mapping results are
   - 0: the views are in place;
   - PORT_HOST_TWIN_TAKEN means that something occupies part of a view.
     This includes the bytes before the requested address back to the
     mapping boundary, every 64 KB on Windows and 16 KB with PORT_LOW_IMAGE.
     Nothing is mapped.
   - -1 with errno set: EINVAL for the arguments, else the host's reason.
   For two views, the runtime reports what occupies a missing fixed
   address or why the host refuses the mapping. It reports the first
   such failure and allows another report after a successful mapping
   of two views. Invalid arguments and conflicts with an existing view
   or the game's own allocation can return without a message. */
int PORT_HOST_CALL port_host_map_twin(void *first, void *second, size_t length);

/* On Linux and Windows, remove the views and try to reserve their fixed
   addresses again. Pass the same arguments as for the mapping.
   Return 0 if the views come down or -1 with errno set on failure.
   Another mapping can take an address before the runtime reserves it again.

   EBUSY leaves everything unchanged while the game uses its part of
   the block. EINVAL means first is NULL, length is zero or the two
   addresses have different offsets from their mapping boundaries.
   On the Mac this call returns 0 and leaves the views in place. */
int PORT_HOST_CALL port_host_unmap_twin(void *first, void *second, size_t length);

/* ---- a part of the game's memory has a new user ----

   The game calls XPhysicalProtect right after it hands memory on:
   - the texture cache lends a block (texture_cache_borrow_memory,
     texture_cache_bitmaps.cpp: PAGE_READWRITE) and takes it back
     (texture_cache_take_back_block: PAGE_READWRITE | PAGE_WRITECOMBINE);
   - a render surface is made, in such a block or at the top of the memory
     (render_target_create_temporary and render_target_create_permanent,
     render_targets.cpp: PAGE_READWRITE | PAGE_WRITECOMBINE);
   - a map gets a block of physical memory (physical_memory_malloc_low,
     map_tags_and_load_progress.cpp, and physical_memory_malloc_fixed,
     physical_memory_stages.h: the protection its caller names);
   - the game state gets its memory (game_state_lifecycle.cpp,
     game_state_module_callbacks.cpp: PAGE_READWRITE, for its last 0x40000
     bytes PAGE_READWRITE | PAGE_WRITECOMBINE);
   - a film begins (movie_player.cpp): its whole block PAGE_READONLY, each
     part it takes PAGE_READWRITE, the frame texture's pixels PAGE_READWRITE |
     PAGE_WRITECOMBINE.

   Host code that keeps copies of the game's memory, such as the graphics
   backend's images of render targets, has to drop those in the range then: the
   new user writes there next, and a copy written back later would undo that. */

/* The call gives the range rounded out to whole pages and the game's
   PAGE_ word as it is. It runs on the calling thread with no runtime lock
   held. On Linux and Windows it uses host pages and the game's addresses
   (physical address | 0x80000000). It runs if the protection request
   succeeds. On pages larger
   than 4 KB, a read-only request leaves partially covered pages unchanged.
   On the Mac the call uses 4 KB pages and adds GUEST_BIAS to the game's
   address. The Mac leaves page protection unchanged. */
typedef void (PORT_HOST_CALL *port_host_physical_protected)(void *address, size_t length, unsigned long protection);
/* sets that call in the place of the one before (NULL, as at the start: none).
   Any thread may set it */
void PORT_HOST_CALL port_host_physical_protect_call(port_host_physical_protected call);

/* ---- memory for instructions written at run time ----

   The graphics folder writes the steps of a draw's colors and of a vertex
   program as the processor's own instructions. There are 32 blocks at most, of
   both kinds together. The host picks a block's address, never one in the
   game's memory. Each block starts on a page boundary, on Windows a 64 KB
   boundary. On Linux the mapping is private. Any thread may make these calls.

   No thread may run bytes that are being written. On x86 nothing else has to
   be done between writing instructions and running them. C code of the Linux
   program calls a function with the stack on a 16-byte boundary, that of the
   Windows program on a 4-byte one, so written code that keeps 16-byte values
   there aligns it itself. */

/* A block of length bytes, rounded up to whole pages and zero-filled, that may
   be read, written and run at once: a thread may write into one part of a page
   while others run what stands in another.

   name is a short label for port_host_code_memory_name (NULL or "": none).
   Where the Linux kernel keeps names for such memory the process's map shows
   it too, as "[anon:NAME]", which tells a profile this code from the rest: so
   it has under 80 bytes, and no backslash, backquote, dollar sign or
   square bracket.

   NULL with errno set where there is none, and the caller goes on without
   written code: EINVAL for zero length or overflow in rounding up,
   ENOMEM where the host has no memory or the 32 blocks are out. On Linux
   EACCES or EPERM can mean the system forbids memory that is writable and
   runnable at once. */
void *PORT_HOST_CALL port_host_code_memory(size_t length, const char *name);

/* A block that is never writable and runnable at once. It can be written and
   not run until the next call says that a part is ready. This is the one for
   code that is written once and run often: a virus scanner takes memory that
   can be both for the sign of a program that unpacks itself, and some systems
   refuse it. */
void *PORT_HOST_CALL port_host_code_pages(size_t length, const char *name);

/* Makes a part of such a block runnable and no longer writable (run not 0), or
   writable again (run 0). Every page that the part touches changes, so no
   thread may be running code in a page that is made writable. A change costs
   10 to 30 millionths of a second while other threads run: code that is
   written anew for each draw uses port_host_code_memory. On ARM64 the
   instruction cache is cleared for a part that becomes runnable. 0, or -1 with
   errno set: EINVAL for zero length or a part outside a block of this kind. */
int PORT_HOST_CALL port_host_code_pages_run(void *at, size_t length, int run);

/* Takes a whole block of either kind away, by the address it was given at. No
   thread may be running code in it. 0, or -1 with errno EINVAL for an address
   that is not a block's start, or one freed already. */
int PORT_HOST_CALL port_host_code_memory_free(void *address);

/* The name of the block that an address is in: "" for one without, its first
   79 bytes when it is longer, and NULL for an address in no block. The
   address's place in the block goes into *offset (NULL: not wanted). The text
   is the runtime's, and good until the block is freed. The call takes no lock
   and allocates nothing, so the report of a crash in written code can make it
   on the thread that crashed (windows/start.c). */
const char *PORT_HOST_CALL port_host_code_memory_name(const void *address, size_t *offset);

#ifdef __cplusplus
}
#endif

#endif
