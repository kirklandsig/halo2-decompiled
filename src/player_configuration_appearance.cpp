// @flags /O2 /Gr
// Reads the appearance of a player from the cache of recently met players, for the lists that show it.
#include "base_definitions.h"
#include <string.h>
#include "player_configuration_appearance.h"
#include "player_team_colors.h"
#include "recent_player_records.h"

// The part of s_recent_player that this file reads. All four colors are copied as one long.
struct s_recent_player_appearance_source
{
	byte unknown00[offsetof(s_recent_player, colors)];
	long colors;
	byte model;
	byte emblem_foreground;
	byte emblem_background;
	byte emblem_flags;
};
CHECK_OFFSET(s_recent_player_appearance_source, emblem_flags, offsetof(s_recent_player, emblem_flags));

// An s_player_appearance with its four colors as one long.
struct s_player_appearance_output
{
	long colors;
	byte model;
	byte emblem_foreground;
	byte emblem_background;
	byte emblem_flags;
	long cleared_tail[2]; /* The last eight bytes stay zero. */
};
CHECK_SIZE(s_player_appearance_output, sizeof(s_player_appearance));
CHECK_OFFSET(s_player_appearance_output, model, offsetof(s_player_appearance, model));
CHECK_OFFSET(s_player_appearance_output, emblem_flags, offsetof(s_player_appearance, emblem_flags));

// Copies the colors, model and emblem of a recently met player into an appearance and clears the rest of it.
// @retail 0x80de0
void player_configuration_get_appearance(s_player_appearance_output *appearance, const s_recent_player_appearance_source *source)
{
	memset(appearance, 0, sizeof(*appearance));
	appearance->colors = source->colors;
	appearance->model = source->model;
	appearance->emblem_foreground = source->emblem_foreground;
	appearance->emblem_background = source->emblem_background;
	appearance->emblem_flags = source->emblem_flags;
}
