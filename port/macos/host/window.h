/* port/macos/host/window.h: pages and small blocks inside the window of the game's 4-byte addresses (window.c). Every
   pointer returned here is a host pointer into the window, so its lower 4 bytes are the game's address. */
#include <stddef.h>
#include <stdint.h>

/* zeroed, readable and writable pages; NULL when there is no room. fixed: at that game address, else anywhere */
void *window_pages(size_t size, uint32_t fixed);
/* Releases the whole run and returns 1 if the address lies in its first page. Otherwise returns 0. */
int window_release(void *address);
/* a block of the heap, on a 16-byte boundary, cleared with zero set; NULL when there is no room */
void *window_alloc(size_t size, int zero);
/* block: as a host pointer or as the game has it, in 4 bytes; NULL is nothing */
void window_free(void *block);
