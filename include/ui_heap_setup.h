/* Creates and releases the memory pool that the user interface's screens and widgets are allocated from. */

#ifndef UI_HEAP_SETUP_H
#define UI_HEAP_SETUP_H

struct s_loop_allocator;

/* game_memory_switch_stage creates the pool for the stage chosen by game_memory_select_stage. */
void __stdcall user_interface_memory_pool_create(long stage);

void __fastcall user_interface_memory_pool_release(void);

extern s_loop_allocator *g_ui_heap;

#endif
