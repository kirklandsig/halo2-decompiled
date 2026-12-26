/* Returning a block to the user interface memory pool. */

#ifndef UI_HEAP_RELEASE_BLOCK_H
#define UI_HEAP_RELEASE_BLOCK_H

/* Return a live block to the UI pool. The pointer must be non-null and the caller's copy stays unchanged. */
void __stdcall user_interface_memory_pool_return_block(void *pointer);

#endif
