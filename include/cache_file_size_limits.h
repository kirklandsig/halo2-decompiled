/* The largest size of a map file for each type of map. */

#ifndef CACHE_FILE_SIZE_LIMITS_H
#define CACHE_FILE_SIZE_LIMITS_H

enum
{
	k_bytes_per_megabyte = 0x100000,
	k_maximum_campaign_map_size = 280 * k_bytes_per_megabyte,
	k_maximum_multiplayer_map_size = 80 * k_bytes_per_megabyte,
	k_maximum_main_menu_map_size = 80 * k_bytes_per_megabyte,
	k_maximum_shared_map_size = 180 * k_bytes_per_megabyte,
	k_maximum_campaign_shared_map_size = 520 * k_bytes_per_megabyte
};

/* Returns the limit in bytes for an e_map_type, or zero for an unknown type. */
long __fastcall cache_file_get_maximum_size(long type);

#endif
