/* The level lists use separate pools of campaign and multiplayer handles. */

#ifndef MULTIPLAYER_MAP_PACKAGES_H
#define MULTIPLAYER_MAP_PACKAGES_H

struct s_content_item;

/* Entry 13 of g_game_subsystem_callback_table manages both pools across map loads. */
void level_handle_tables_initialize(void);

void level_handle_tables_dispose(void);

/* A missing, unreadable or rejected patch makes level_load_content_maps flag a main menu error. */
bool __stdcall level_load_map_patch(s_content_item *item);

#endif
