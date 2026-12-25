// @flags /O2 /Gr
// Reads the appearance of a player from the cache of recently met players, for the lists that show it.
#include "base_definitions.h"
#include <string.h>
#include "player_configuration_appearance.h"

// The cached player stores all four colors in one word of 32 bits.
struct s_player_status_source
{
	byte unknown00[0x4c];
	long colors;
	byte model;
	byte emblem_foreground;
	byte emblem_background;
	byte emblem_flags;
};

// The lists read the colors from value and the model and emblem from flags.
struct s_player_status_values
{
	long value;
	byte flags[4];
	long unknown08;
	long unknown0c;
};

// @retail 0x80de0
void player_configuration_get_appearance(s_player_status_values *values, const s_player_status_source *source)
{
	memset(values, 0, sizeof(*values));
	values->value = source->colors;
	values->flags[0] = source->model;
	values->flags[1] = source->emblem_foreground;
	values->flags[2] = source->emblem_background;
	values->flags[3] = source->emblem_flags;
}
