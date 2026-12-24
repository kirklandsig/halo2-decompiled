#ifndef POSTGAME_STATISTICS_STORAGE_H
#define POSTGAME_STATISTICS_STORAGE_H

#include "ui_widget_base.h"

struct s_postgame_player
{
	s_postgame_player();
	word name[0x20];
	word team_name[0x10];
	long kills;
	long times_killed;
	long assisted_kills;
	long self_kills;
	short standing;
	short team_index;
	bool has_no_team;
	byte unknown75[3];
	long level;
	long medal_count;
	dword medals;
	long count;
	long value;
	long head_hits;
	/* the kills of each player */
	long values[0x10];
	dword appearance[4];
	word standing_text[0x10];
	s_id_triplet id;
	long primary_mode_statistic;
	long secondary_mode_statistic;
};

struct s_postgame_team
{
	s_postgame_team();
	word name[0x20];
	word score[0x10];
	short standing;
	short color_index;
	word place[0x10];
};

typedef char assert_postgame_player_size[(sizeof(s_postgame_player) == 0x114) ? 1 : -1];
typedef char assert_postgame_team_size[(sizeof(s_postgame_team) == 0x84) ? 1 : -1];

extern s_postgame_player g_postgame_players[16];
extern s_postgame_team g_postgame_teams[16];

#endif
