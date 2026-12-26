/* How each subsystem starts and stops with the game, a map or a structure, and tracks active and visible clusters. */

#ifndef GAME_SUBSYSTEM_CALLBACKS_H
#define GAME_SUBSYSTEM_CALLBACKS_H

#include "base_definitions.h"
#include "layout_checks.h"

enum { k_game_subsystem_count = 68 };

typedef void (*t_subsystem_callback)();
typedef void (__stdcall *t_subsystem_bsp_change_callback)(short next_bsp_index);
typedef void (__stdcall *t_subsystem_cluster_callback)(
	dword const *old_mask, dword const *new_mask, long cluster_count);

/* Subsystems start in table order and stop in reverse order. initialize and dispose are always
   called and use callback_empty when there is nothing to do. The other callbacks may be null.
   A structure BSP is a section of the level. A change to BSP index NONE leaves the current section.
   The cluster callbacks receive the old and new masks of visible or active areas in that section. */
struct s_subsystem_callbacks
{
	t_subsystem_callback initialize;
	t_subsystem_callback dispose;
	t_subsystem_callback map_begin;
	t_subsystem_callback map_end;
	t_subsystem_callback bsp_begin;
	t_subsystem_callback bsp_end;
	t_subsystem_bsp_change_callback before_bsp_change;
	t_subsystem_cluster_callback visible_clusters_changed;
	t_subsystem_cluster_callback active_clusters_changed;
};
CHECK_SIZE(s_subsystem_callbacks, 0x24);
CHECK_OFFSET(s_subsystem_callbacks, map_begin, 0x8);
CHECK_OFFSET(s_subsystem_callbacks, map_end, 0xc);

extern s_subsystem_callbacks const g_game_subsystem_callback_table[k_game_subsystem_count];

/* Fills table slots that require a callback even when the subsystem has nothing to do. */
void callback_empty();

#endif
