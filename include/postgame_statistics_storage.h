/* The rows of the postgame statistics screen: what postgame_statistics_build_rows (postgame_statistics.cpp)
   copies from the results of the finished game for each player and each team, sorted by standing. */

#ifndef POSTGAME_STATISTICS_STORAGE_H
#define POSTGAME_STATISTICS_STORAGE_H

#include "ui_widget_base.h"

struct s_postgame_player
{
	s_postgame_player();
	word name[0x20];
	/* the player's score as text, not the name of a team */
	word team_name[0x10];
	long kills;
	long times_killed;
	long assisted_kills;
	long self_kills;
	/* the place, 0 for the first */
	short standing;
	/* NONE when the game has no teams */
	short team_index;
	bool has_no_team;
	byte unknown75[3];
	/* the matchmaking level, NONE when the hopper does not limit the parties */
	long level;
	/* the number of medals of every kind together */
	long medal_count;
	/* a bit for each kind of medal to show; of the medals for quick kills (0 to 5) and of those for kills
	   in a row (13 to 17) only the highest has its bit */
	dword medals;
	/* the shots fired */
	long count;
	/* the shots that hit */
	long value;
	/* the headshots */
	long head_hits;
	/* how often this player killed the player of each row */
	long values[0x10];
	/* the emblem and the colors */
	dword appearance[4];
	word standing_text[0x10];
	/* the online identity; the low two bits of c are the guest number */
	s_id_triplet id;
	/* the two extra columns of the player scores, chosen by the game type */
	long primary_mode_statistic;
	long secondary_mode_statistic;
};

struct s_postgame_team
{
	s_postgame_team();
	word name[0x20];
	word score[0x10];
	/* the place, 0 for the first */
	short standing;
	/* the index of the team, which gives the color */
	short color_index;
	/* the place as text */
	word place[0x10];
};

typedef char assert_postgame_player_size[(sizeof(s_postgame_player) == 0x114) ? 1 : -1];
typedef char assert_postgame_team_size[(sizeof(s_postgame_team) == 0x84) ? 1 : -1];

extern s_postgame_player g_postgame_players[16];
extern s_postgame_team g_postgame_teams[16];

#endif
