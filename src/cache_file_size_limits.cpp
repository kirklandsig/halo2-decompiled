// @flags /O2 /arch:SSE /Gr
/* The largest size of a map file for each type of map. The check of a map's header uses it
   (cache_header_verify). */

#include "base_definitions.h"
#include "cache_file_size_limits.h"

// Returns the largest size in bytes. The types are 0 campaign, 1 multiplayer, 2 main menu, 3 shared and
// 4 campaign shared.
// @retail 0x214ed0
long cache_file_get_maximum_size(long type)
{
	long result = 0;

	switch (type)
	{
	case 1:
		result = 0x5000000;
		break;
	case 2:
		result = 0x5000000;
		break;
	case 0:
		result = 0x11800000;
		break;
	case 3:
		result = 0xb400000;
		break;
	case 4:
		result = 0x20800000;
		break;
	}
	return result;
}
