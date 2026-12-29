// @flags /O2 /Gr
// Copies the appearance of a player out of the recent players cache, for the lists of the online menu that show
// it. The cache also holds players who were never met, such as friends.
#include "base_definitions.h"
#include <string.h>
#include "player_configuration_appearance.h"
#include "player_team_colors.h"
#include "recent_player_records.h"

// An s_player_appearance with its four colors as one long, as s_recent_player holds them.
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

// Copies the colors, model and emblem of a cached player into an appearance and clears the rest of it.
// @retail 0x80de0
void player_configuration_get_appearance(s_player_appearance_output *appearance, s_recent_player const *source)
{
	memset(appearance, 0, sizeof(*appearance));
	appearance->colors = source->colors;
	appearance->model = source->model;
	appearance->emblem_foreground = source->emblem_foreground;
	appearance->emblem_background = source->emblem_background;
	appearance->emblem_flags = source->emblem_flags;
}
