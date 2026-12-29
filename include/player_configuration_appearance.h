/* The colors, model and emblem shown beside a recently met player in the online menus. */

#ifndef PLAYER_CONFIGURATION_APPEARANCE_H
#define PLAYER_CONFIGURATION_APPEARANCE_H

struct s_player_appearance_output; /* a view of s_player_appearance (player_team_colors.h) */
struct s_recent_player; /* recent_player_records.h */

/* Copies a recently met player's appearance: the four palette indices of the colors, the model and the
   emblem. Clears the whole s_player_appearance first. */
void __fastcall player_configuration_get_appearance(
	s_player_appearance_output *appearance, s_recent_player const *source);

#endif
