/* For the postgame statistics screen, postgame_statistics_build_rows copies the final results into
   player rows and, in team games, team rows. Each list is sorted by standing, with higher scores
   first among ties. */

#ifndef POSTGAME_STATISTICS_STORAGE_H
#define POSTGAME_STATISTICS_STORAGE_H

#include "ui_widget_base.h"
#include "layout_checks.h"

enum
{
	k_postgame_row_limit = 16, /* the most players and teams of a match */
	k_postgame_name_length = 0x20,
	k_postgame_text_length = 0x10
};

struct s_postgame_player
{
	s_postgame_player();
	word name[k_postgame_name_length];
	word score_text[k_postgame_text_length];
	long kills;
	long times_killed;
	long assisted_kills;
	long self_kills;
	/* First place is 0. */
	short standing;
	/* Outside team games, team_index is always NONE. */
	short team_index;
	/* The row uses default colors when the results list no team for this player. */
	bool has_no_team;
	byte unknown75[3];
	/* The matchmaking level is NONE when the hopper has no party limits. */
	long level;
	/* The total includes every medal earned, even those omitted from the display. */
	long medal_count;
	/* Each bit marks a kind of medal for display. For quick kills (0 to 5) and kills in a row
	   (13 to 17), only the highest medal earned in each group has its bit set. */
	dword medals;
	/* The next three fields total shots fired, shots that hit and headshots, respectively,
	   across damage categories 5 through 38. */
	long shots_fired;
	long shots_hit;
	long head_hits;
	/* Each entry counts this player's kills against the player at that row in the sorted list. */
	long kills_against_player[k_postgame_row_limit];
	/* The row uses the player's emblem and colors. */
	dword appearance[4];
	word standing_text[k_postgame_text_length];
	/* The low two bits of c in the online identity give the guest number. */
	s_id_triplet id;
	/* The game type selects the two extra columns on the player scores screen. */
	long primary_mode_statistic;
	long secondary_mode_statistic;
};

struct s_postgame_team
{
	s_postgame_team();
	word name[k_postgame_name_length];
	word score[k_postgame_text_length];
	/* First place is 0. */
	short standing;
	/* The team index determines the row color. */
	short color_index;
	/* The screen shows the localized text for the team's place. */
	word place[k_postgame_text_length];
};

CHECK_SIZE(s_postgame_player, 0x114);
CHECK_SIZE(s_postgame_team, 0x84);

extern s_postgame_player g_postgame_players[k_postgame_row_limit];
extern s_postgame_team g_postgame_teams[k_postgame_row_limit];

#endif
