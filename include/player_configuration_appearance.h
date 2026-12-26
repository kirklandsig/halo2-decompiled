/* The colors, model and emblem shown beside a recently met player in the online menus. */

#ifndef PLAYER_CONFIGURATION_APPEARANCE_H
#define PLAYER_CONFIGURATION_APPEARANCE_H

struct s_player_status_values;
struct s_player_status_source;

/* Clears appearance, then copies the four palette indices, model and emblem fields from the cache. */
void __fastcall player_configuration_get_appearance(
	s_player_status_values *appearance, const s_player_status_source *source);

#endif
