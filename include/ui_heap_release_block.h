/* Returning a block to the user interface memory pool. */

#ifndef UI_HEAP_RELEASE_BLOCK_H
#define UI_HEAP_RELEASE_BLOCK_H

/* Gives a block back to the pool. The caller's own pointer is not cleared. */
void __stdcall user_interface_memory_pool_return_block(void *pointer);

#endif
