/* The game keeps separate lists of campaign and multiplayer maps. Downloaded map packages can add
   a multiplayer map or replace one with the same map ID. */

#ifndef MULTIPLAYER_MAP_PACKAGES_H
#define MULTIPLAYER_MAP_PACKAGES_H

#include "base_definitions.h"

enum
{
	k_campaign_level_limit = 20,
	k_multiplayer_level_limit = 50,
	k_content_path_capacity = 0x104,
	k_content_display_name_capacity = 0x80
};

/* One directory and display name from the search for downloaded content. Both include room for a terminator. */
struct s_content_item
{
	char directory[k_content_path_capacity];
	wchar_t display_name[k_content_display_name_capacity];
};

/* The map loader joins the content directory and the file name from patch.lvl here.
   The shorter map_path in the list can truncate the result. */
struct s_level_path
{
	char string[k_content_path_capacity];
};

/* Allocates a pool of level handles for each list, campaign and multiplayer. Each handle is an
   s_level_datum record for one map. Both pools survive map changes. */
void level_handle_tables_initialize(void);

void level_handle_tables_dispose(void);

/* Read patch.lvl in the content directory. Return true if the map was installed, even if its preview
   could not be updated. A missing or invalid package or a full list with no matching map returns false. */
bool __stdcall level_load_map_patch(s_content_item *item);

#endif
