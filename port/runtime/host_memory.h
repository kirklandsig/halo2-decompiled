/* port/runtime/host_memory.h: one block of memory seen at two fixed
   addresses, as a plain C call for the port's host code. The console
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

/* what port_host_map_twin returns when an address it needs is in use */
#define PORT_HOST_TWIN_TAKEN 1

/* Maps one block of length bytes, zero-filled, readable and writable, at
   first and at second; second may be NULL for one view only. Both
   addresses are multiples of the page (4 KB), and the views must not
   overlap. Returns 0 when both views are in place;
   PORT_HOST_TWIN_TAKEN when something already sits in either view's
   range (on Windows also between the 64 KB boundary and the address),
   with nothing mapped (a Linux program may then start again with the
   host's address randomisation off, as graphics_memory.c does); -1 with
   errno set otherwise (EINVAL for the arguments, among them two addresses
   at different places in their 64 KB units on Windows). Thread-safe. */
int PORT_HOST_CALL port_host_map_twin(void *first, void *second, size_t length);

/* Takes the views away (the same arguments as the map). On Windows, when
   the block holds the end of the game's physical memory (above), the
   reservation of that part comes back; while the game's memory is
   allocated there the call refuses: -1 with errno EBUSY, nothing changed.
   0, or -1 with errno set. */
int PORT_HOST_CALL port_host_unmap_twin(void *first, void *second, size_t length);

#ifdef __cplusplus
}
#endif

#endif
