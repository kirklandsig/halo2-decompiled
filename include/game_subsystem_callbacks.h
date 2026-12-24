#ifndef GAME_SUBSYSTEM_CALLBACKS_H
#define GAME_SUBSYSTEM_CALLBACKS_H

#include "base_definitions.h"

typedef void (*t_subsystem_440dd8_callback)();
typedef void (__stdcall *t_subsystem_440dd8_callback_18)(short);
typedef void (__stdcall *t_subsystem_440dd8_callback_20)(dword const *, dword const *, long);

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

#endif
