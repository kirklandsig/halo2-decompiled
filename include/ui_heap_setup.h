/* Creates and releases the memory pool that the user interface's screens and widgets are allocated from. */

#ifndef UI_HEAP_SETUP_H
#define UI_HEAP_SETUP_H

struct s_loop_allocator;

extern s_loop_allocator *g_ui_heap;

/* Create a pool that reuses gaps without moving widgets. Shared menus get 1 MB, online campaign
   gets 384 KB and offline campaign gets 96 KB. A failed allocation leaves g_ui_heap null. */
void __stdcall user_interface_memory_pool_create(long stage);

/* Destroy the pool if present and clear g_ui_heap. */
void __fastcall user_interface_memory_pool_release(void);

#endif
