// @flags /O2 /Gr
// Reads the appearance of a player from the cache of recently met players, for the lists that show it.
#include "base_definitions.h"
#include <string.h>
#include "player_configuration_appearance.h"
#include "player_team_colors.h"
#include "recent_player_records.h"

// The cache holds four palette indices in one 32-bit value. The menu copies
// them as a signed long and the remaining appearance fields one byte at a time.
struct s_player_status_source
{
	byte unknown00[offsetof(s_recent_player, colors)];
	long colors;
	byte model;
	byte emblem_foreground;
	byte emblem_background;
	byte emblem_flags;
};
CHECK_OFFSET(s_player_status_source, emblem_flags, offsetof(s_recent_player, emblem_flags));

struct s_player_status_values
{
	long colors;
	byte model;
	byte emblem_foreground;
	byte emblem_background;
	byte emblem_flags;
	long unknown08;
	long unknown0c;
};
CHECK_SIZE(s_player_status_values, sizeof(s_player_appearance));
CHECK_OFFSET(s_player_status_values, model, offsetof(s_player_appearance, model));
CHECK_OFFSET(s_player_status_values, emblem_flags, offsetof(s_player_appearance, emblem_flags));

// @retail 0x80de0
void player_configuration_get_appearance(s_player_status_values *appearance, const s_player_status_source *source)
{
	memset(appearance, 0, sizeof(*appearance));
	appearance->colors = source->colors;
	appearance->model = source->model;
	appearance->emblem_foreground = source->emblem_foreground;
	appearance->emblem_background = source->emblem_background;
	appearance->emblem_flags = source->emblem_flags;
}
