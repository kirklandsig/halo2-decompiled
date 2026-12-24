// @flags /O2 /Gr
// Reads the appearance of a player from the cache of recently met players, for the lists that show it.
#include "base_definitions.h"
#include <string.h>

// a player of the cache: the four colors, the model and the emblem
struct s_player_status_source
{
	byte unknown00[0x4c];
	long colors;
	byte model;
	byte emblem_foreground;
	byte emblem_background;
	byte emblem_flags;
};

// the appearance as the lists take it: the colors in value, then the model and the emblem's bytes in flags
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
