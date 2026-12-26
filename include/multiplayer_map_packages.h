/* The level lists use separate pools of campaign and multiplayer handles. */

#ifndef MULTIPLAYER_MAP_PACKAGES_H
#define MULTIPLAYER_MAP_PACKAGES_H

#include "base_definitions.h"

/* the room in the two level lists */
enum
{
	k_campaign_level_limit = 20,
	k_multiplayer_level_limit = 50
};

/* A directory of downloaded content */
struct s_content_item
{
	char directory[0x104];
	wchar_t display_name[0x80];
};

struct s_level_path
{
	char string[0x104];
};

/* Entry 13 of g_game_subsystem_callback_table manages both pools across map loads. */
void level_handle_tables_initialize(void);

void level_handle_tables_dispose(void);

/* A missing, unreadable or rejected patch makes level_load_content_maps flag a main menu error. */
bool __stdcall level_load_map_patch(s_content_item *item);

#endif
