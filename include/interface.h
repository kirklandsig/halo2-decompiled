/* The interface callbacks in g_game_subsystem_callback_table set up the HUD, first-person weapons and
   mission objectives. */

#ifndef INTERFACE_H
#define INTERFACE_H

void interface_start_parts(void);

/* Each new map starts with all five objectives hidden and the default text colors restored. */
void interface_initialize_for_new_map(void);

void interface_dispose_from_old_map(void);

/* Gives the tag in a slot of the interface tag list. The caller supplies a valid slot. */
long __fastcall interface_globals_tag_at(short asset_kind);

#endif
