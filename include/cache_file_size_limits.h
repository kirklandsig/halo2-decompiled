/* The largest size of a map file for each type of map. */

#ifndef CACHE_FILE_SIZE_LIMITS_H
#define CACHE_FILE_SIZE_LIMITS_H

enum
{
	/* bytes. A cache file has the size for the maps it takes. */
	k_maximum_campaign_map_size = 280 * 0x100000,
	k_maximum_multiplayer_map_size = 80 * 0x100000,
	k_maximum_main_menu_map_size = 80 * 0x100000,
	k_maximum_shared_map_size = 180 * 0x100000,
	k_maximum_campaign_shared_map_size = 520 * 0x100000
};

/* Returns the largest size in bytes of a map of an e_map_type. */
long __fastcall cache_file_get_maximum_size(long type);

#endif
