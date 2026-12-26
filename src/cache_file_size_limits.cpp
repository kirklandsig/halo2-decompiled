// @flags /O2 /arch:SSE /Gr
/* The largest size of a map file for each type of map. The check of a map's header uses it
   (cache_header_verify). */

#include "base_definitions.h"
#include "cache_file_size_limits.h"
#include "map_tags_and_load_progress.h"

// Returns the largest size in bytes of a map of an e_map_type.
// @retail 0x214ed0
long cache_file_get_maximum_size(long type)
{
	long result = 0;

	switch (type)
	{
	case _map_type_multiplayer:
		result = k_maximum_multiplayer_map_size;
		break;
	case _map_type_main_menu:
		result = k_maximum_main_menu_map_size;
		break;
	case _map_type_campaign:
		result = k_maximum_campaign_map_size;
		break;
	case _map_type_shared:
		result = k_maximum_shared_map_size;
		break;
	case _map_type_campaign_shared:
		result = k_maximum_campaign_shared_map_size;
		break;
	}
	return result;
}
