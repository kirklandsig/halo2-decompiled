// @flags /O2 /Gr
// Variant presets use engine indices 0 through 6. The corresponding file types
// skip profiles, Race and Headhunter and follow a different order on disk.

#include "base_definitions.h"
#include "saved_game_variant_types.h"

// @retail 0x216ab0
long game_variant_get_file_type(long index)
{
	switch (index)
	{
	case 0: return 1;
	case 1: return 4;
	case 2: return 5;
	case 3: return 2;
	case 4: return 7;
	case 5: return 8;
	case 6: return 9;
	default: __assume(0);
	}
}

// @retail 0x216b00
long saved_game_get_variant_index(long type)
{
	switch (type)
	{
	case 1: return 0;
	case 4: return 1;
	case 5: return 2;
	case 2: return 3;
	case 7: return 4;
	case 8: return 5;
	case 9: return 6;
	default: __assume(0);
	}
}
