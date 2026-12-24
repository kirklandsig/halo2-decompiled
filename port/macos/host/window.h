/* port/macos/host/window.h: pages and small blocks inside the window of the game's 4-byte addresses (window.c). Every
   pointer here is a host pointer into the window, so its lower 4 bytes are the game's address. */
#include <stddef.h>
#include <stdint.h>

/* zeroed, readable and writable pages; NULL when there is no room. fixed: at that game address, else anywhere */
void *window_pages(size_t size, uint32_t fixed);
/* gives back what window_pages returned at this address; 0 when nothing starts there */
int window_release(void *address);
void *window_alloc(size_t size, int zero);
void window_free(void *block);
