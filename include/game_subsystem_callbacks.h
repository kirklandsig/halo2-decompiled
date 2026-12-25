/* The table that starts and stops every part of the game (game_engine_shared_rules.cpp). A callback that a
   part does not need is NULL or callback_empty. */

#ifndef GAME_SUBSYSTEM_CALLBACKS_H
#define GAME_SUBSYSTEM_CALLBACKS_H
#include "base_definitions.h"

typedef void (*t_subsystem_440dd8_callback)();
typedef void (__stdcall *t_subsystem_440dd8_callback_18)(short);
typedef void (__stdcall *t_subsystem_440dd8_callback_20)(dword const *, dword const *, long);

/* The callbacks of one part of the game. The table is walked from the first entry to the last to start
   something, and from the last to the first to end it.
   initialize, field_4        the start and the end of the program
   field_8, field_c           the start and the end of a map
   bsp_begin, bsp_end         the start and the end of play in a structure bsp
   before_bsp_change          gets the index of the structure bsp to come, or -1 for none
   visible_clusters_changed, active_clusters_changed
                              get the old and the new cluster bits and the number of clusters */
struct s_subsystem_callbacks
{
    t_subsystem_440dd8_callback initialize;
    t_subsystem_440dd8_callback field_4;
    t_subsystem_440dd8_callback field_8;
    t_subsystem_440dd8_callback field_c;
    t_subsystem_440dd8_callback bsp_begin;
    t_subsystem_440dd8_callback bsp_end;
    t_subsystem_440dd8_callback_18 before_bsp_change;
    t_subsystem_440dd8_callback_20 visible_clusters_changed;
    t_subsystem_440dd8_callback_20 active_clusters_changed;
};
typedef char assert_subsystem_440dd8_size[(sizeof(s_subsystem_callbacks) == 0x24) ? 1 : -1];
extern s_subsystem_callbacks const g_game_subsystem_callback_table[68];

/* Fills table slots that require a callback even when the subsystem has nothing to do. */
void callback_empty();

#endif
