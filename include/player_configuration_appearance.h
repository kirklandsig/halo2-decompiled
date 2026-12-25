/* Reads the appearance of a player from the cache of recently met players, for the lists that show it. */

#ifndef PLAYER_CONFIGURATION_APPEARANCE_H
#define PLAYER_CONFIGURATION_APPEARANCE_H

struct s_player_status_values;
struct s_player_status_source;

void __fastcall player_configuration_get_appearance(
	s_player_status_values *values, const s_player_status_source *source);

#endif
