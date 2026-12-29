/* Creates and releases the memory pool that the user interface's screens and widgets are allocated from. */

#ifndef UI_HEAP_SETUP_H
#define UI_HEAP_SETUP_H

struct s_loop_allocator;

extern s_loop_allocator *g_ui_heap;

/* Creates the UI memory pool in g_ui_heap for an e_game_memory_stage (game_memory_stage_callbacks.h).
   Menus, multiplayer and distributed campaigns (network games where the host decides and other machines
   predict) use the shared stage and get a 1 MB pool. Local campaigns
   get 384 KB while connected to the online service and 96 KB otherwise. The pool reuses gaps without
   moving widgets. A failed allocation leaves g_ui_heap null. */
void __stdcall user_interface_memory_pool_create(long stage);

/* Destroy the pool if present and clear g_ui_heap. Its pages become available when the memory stage ends. */
void __fastcall user_interface_memory_pool_release(void);

#endif
