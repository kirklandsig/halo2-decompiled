/* The colors, model and emblem shown beside a recently met player in the online menus. */

#ifndef PLAYER_CONFIGURATION_APPEARANCE_H
#define PLAYER_CONFIGURATION_APPEARANCE_H

struct s_player_status_values;
struct s_player_status_source;

/* source is a view of s_recent_player. Clears the whole s_player_appearance in appearance,
   then copies the four palette indices, model and emblem fields. */
void __fastcall player_configuration_get_appearance(
	s_player_status_values *appearance, const s_player_status_source *source);

#endif
